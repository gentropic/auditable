// geas streaming + byte-clean I/O, and the GNU-coreutils behaviour of the text commands.
//
// An instrumented backend (`Seekable`) records every read and write so the tests can
// prove a command read only what it needed — head reads the first chunk, tail seeks
// to the end, grep -q stops — and that a redirect writes in chunks, not all at the end.

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import { createShell } from '../ext/geas/src/api.js';
import { VFS, MemoryBackend } from '../ext/vfs/index.js';

class Seekable extends MemoryBackend {
  static type = 'seekable';
  constructor() { super(); this.log = []; }
  get rangeReadable() { return true; }
  get rangeWritable() { return true; }
  async readFile(p, enc) { this.log.push(['readFile', p]); return super.readFile(p, enc); }
  async _bytes(p) {
    try { return await super.readFile(p, 'bytes'); }
    catch (e) { if (e.code === 'ENOENT') return new Uint8Array(0); throw e; }
  }
  async readRange(p, off, len) {
    this.log.push(['readRange', p, off, len]);
    return (await super.readFile(p, 'bytes')).slice(off, off + len);
  }
  async writeRange(p, off, data) {
    this.log.push(['writeRange', p, off, data.length]);
    const cur = await this._bytes(p);
    const out = new Uint8Array(Math.max(cur.length, off + data.length));
    out.set(cur); out.set(data, off);
    await super.writeFile(p, out);
  }
  async truncate(p, size) {
    this.log.push(['truncate', p, size]);
    const cur = await this._bytes(p);
    const out = new Uint8Array(size); out.set(cur.subarray(0, size));
    await super.writeFile(p, out);
  }
}

function sh(opts = {}) {
  const vfs = new VFS();
  const backend = opts.seekable ? new Seekable() : new MemoryBackend();
  vfs._mounts.set('/', backend);
  const out = [], err = [];
  const shell = createShell({
    vfs, cwd: '/', env: { HOME: '/' },
    stdout: (t) => out.push(String(t)), stderr: (t) => err.push(String(t)),
  });
  return {
    shell, vfs, backend,
    run: async (src) => { out.length = 0; err.length = 0; const r = await shell.exec(src); return { code: r.exitCode, out: out.join(''), err: err.join('') }; },
  };
}

const bytes = (n, seed = 1) => { const b = new Uint8Array(n); let x = seed; for (let i = 0; i < n; i++) { x = (x * 1103515245 + 12345) >>> 0; b[i] = x >>> 24; } return b; };
const lines = (n) => Array.from({ length: n }, (_, i) => `line ${i + 1}`).join('\n') + '\n';

describe('bytes pass through untouched', () => {
  it('cat a > b copies binary exactly', async () => {
    const t = sh();
    const data = bytes(300000);
    await t.vfs.writeFile('/a.bin', data);
    await t.run('cat /a.bin > /b.bin');
    assert.deepEqual(await t.vfs.readFile('/b.bin', 'bytes'), data);
  });
  it('through a pipe, tee, head -c and tail -c', async () => {
    const t = sh();
    const data = bytes(200000, 7);
    await t.vfs.writeFile('/a.bin', data);
    await t.run('cat /a.bin | cat | tee /t.bin | head -c 150000 > /h.bin');
    assert.deepEqual(await t.vfs.readFile('/h.bin', 'bytes'), data.subarray(0, 150000));
    await t.run('tail -c 1000 /a.bin > /tl.bin');
    assert.deepEqual(await t.vfs.readFile('/tl.bin', 'bytes'), data.subarray(199000));
  });
  it('base64 round-trips binary', async () => {
    const t = sh();
    const data = bytes(10001, 3);
    await t.vfs.writeFile('/a.bin', data);
    const enc = await t.run('base64 /a.bin');
    assert.equal(enc.out.replace(/\n/g, ''), Buffer.from(data).toString('base64'));
    assert.ok(enc.out.split('\n').every((l) => l.length <= 76));
    await t.run('base64 /a.bin | base64 -d > /b.bin');
    assert.deepEqual(await t.vfs.readFile('/b.bin', 'bytes'), data);
  });
  it('wc counts bytes, not characters (-m counts characters)', async () => {
    const t = sh();
    await t.vfs.writeFile('/u.txt', 'héllo wörld\n');
    assert.equal((await t.run('wc -c /u.txt')).out, '14 /u.txt\n');
    assert.equal((await t.run('wc -m /u.txt')).out, '12 /u.txt\n');
    assert.equal((await t.run('wc -w < /u.txt')).out, '2\n');
  });
  it('hashes match node:crypto on binary input, streamed', async () => {
    const t = sh();
    const data = bytes(2_500_000, 9);
    await t.vfs.writeFile('/a.bin', data);
    for (const a of ['md5', 'sha1', 'sha256', 'sha512']) {
      const r = await t.run(`${a}sum /a.bin`);
      assert.equal(r.out, `${crypto.createHash(a).update(data).digest('hex')}  /a.bin\n`, a);
    }
  });
  it('md5sum -c checks a list', async () => {
    const t = sh();
    await t.vfs.writeFile('/x', 'x\n');
    await t.vfs.writeFile('/y', 'y\n');
    await t.run('md5sum /x /y > /sums');
    await t.vfs.writeFile('/y', 'changed\n');
    const r = await t.run('md5sum -c /sums');
    assert.equal(r.code, 1);
    assert.equal(r.out, '/x: OK\n/y: FAILED\n');
    assert.match(r.err, /1 computed checksum did NOT match/);
  });
  it('cksum matches GNU', async () => {
    const t = sh();
    assert.equal((await t.run("printf 'hello\\n' | cksum")).out, '3015617425 6\n');
  });
  it('a UTF-8 character split across two chunks still matches', async () => {
    const t = sh({ seekable: true });
    const pad = 'a'.repeat((1 << 20) - 1);
    await t.vfs.writeFile('/u.txt', pad + 'é\n');      // é straddles the 1 MiB boundary
    const r = await t.run('grep -c é /u.txt');
    assert.equal(r.out, '1\n');
  });
});

describe('files are read a chunk at a time', () => {
  it('head reads only the first chunk of a big file', async () => {
    const t = sh({ seekable: true });
    await t.vfs.writeFile('/big.txt', lines(400000));         // ~5 MB
    t.backend.log.length = 0;
    const r = await t.run('head -n 3 /big.txt');
    assert.equal(r.out, 'line 1\nline 2\nline 3\n');
    const reads = t.backend.log.filter((e) => e[0] === 'readRange');
    assert.equal(reads.length, 1);
    assert.equal(t.backend.log.filter((e) => e[0] === 'readFile').length, 0);
  });
  it('tail seeks to the end', async () => {
    const t = sh({ seekable: true });
    await t.vfs.writeFile('/big.txt', lines(400000));
    t.backend.log.length = 0;
    const r = await t.run('tail -n 2 /big.txt');
    assert.equal(r.out, 'line 399999\nline 400000\n');
    const reads = t.backend.log.filter((e) => e[0] === 'readRange');
    assert.ok(reads.every((e) => e[2] > 4_000_000), 'only the end is read');
  });
  it('grep -q and grep -m stop reading', async () => {
    const t = sh({ seekable: true });
    await t.vfs.writeFile('/big.txt', lines(400000));
    t.backend.log.length = 0;
    assert.equal((await t.run('grep -q "line 2" /big.txt')).code, 0);
    assert.equal(t.backend.log.filter((e) => e[0] === 'readRange').length, 1);
    assert.equal((await t.run('grep -m 2 "line 1" /big.txt')).out, 'line 1\nline 10\n');
  });
  it('< file streams too', async () => {
    const t = sh({ seekable: true });
    await t.vfs.writeFile('/big.txt', lines(400000));
    t.backend.log.length = 0;
    assert.equal((await t.run('head -n 1 < /big.txt')).out, 'line 1\n');
    assert.equal(t.backend.log.filter((e) => e[0] === 'readRange').length, 1);
  });
  it('> file writes as output is produced, not once at the end', async () => {
    const t = sh({ seekable: true });
    await t.vfs.writeFile('/big.txt', lines(400000));
    t.backend.log.length = 0;
    await t.run('cat /big.txt > /copy.txt');
    const writes = t.backend.log.filter((e) => e[0] === 'writeRange' && e[1] === '/copy.txt');
    assert.ok(writes.length >= 4, `chunked writes, got ${writes.length}`);
    assert.equal(await t.vfs.readFile('/copy.txt', 'text'), lines(400000));
    await t.run('echo more >> /copy.txt');
    assert.ok((await t.vfs.readFile('/copy.txt', 'text')).endsWith('line 400000\nmore\n'));
    await t.run('true > /copy.txt');
    assert.equal(await t.vfs.readFile('/copy.txt', 'text'), '');
  });
});

describe('pipes stop their producers', () => {
  it('a stage that finishes closes its input', async () => {
    const t = sh();
    let pushed = 0;
    t.shell.builtins.set('gen', async (argv, ctx) => {
      for (let i = 0; ; i++) {
        pushed++;
        try { await ctx.stdout(`${i}\n`); } catch (e) { if (e && e._pipeClosed) return 0; throw e; }
      }
    });
    assert.equal((await t.run('gen | grep -m 1 7')).out, '7\n');
    assert.ok(pushed < 1000);
    pushed = 0;
    assert.equal((await t.run('gen | true; echo done')).out, 'done\n');
    assert.ok(pushed < 1000);
  });
  it('while read streams a pipe a line at a time', async () => {
    const t = sh();
    let pushed = 0;
    t.shell.builtins.set('gen', async (argv, ctx) => {
      for (let i = 1; i <= 100000; i++) {
        pushed++;
        try { await ctx.stdout(`${i}\n`); } catch (e) { if (e && e._pipeClosed) return 0; throw e; }
      }
    });
    const r = await t.run('gen | while read n; do if [ "$n" = 3 ]; then echo found $n; break; fi; done');
    assert.equal(r.out, 'found 3\n');
    assert.ok(pushed < 1000, `producer stopped early, pushed ${pushed}`);
  });
  it('read takes one record and leaves the rest', async () => {
    const t = sh();
    await t.vfs.writeFile('/f.csv', 'id,name\n1,a\n2,b\n');
    assert.equal((await t.run('{ read header; cat; } < /f.csv')).out, '1,a\n2,b\n');
    assert.equal((await t.run('cat /f.csv | { read h; echo "[$h]"; wc -l; }')).out, '[id,name]\n2\n');
    assert.equal((await t.run('while IFS=, read a b; do echo "$b"; done < /f.csv')).out, 'name\na\nb\n');
  });
});

describe('grep', () => {
  const t0 = async () => {
    const t = sh();
    await t.vfs.mkdir('/d');
    await t.vfs.mkdir('/d/sub');
    await t.vfs.writeFile('/d/a.txt', 'alpha\nbeta\ngamma\ndelta\nepsilon\n');
    await t.vfs.writeFile('/d/sub/b.txt', 'beta two\nzeta\n');
    await t.vfs.writeFile('/d/sub/c.log', 'beta log\n');
    return t;
  };
  it('BRE, ERE, fixed strings, -w -x', async () => {
    const t = await t0();
    assert.equal((await t.run("grep 'l\\(t\\|p\\)' /d/a.txt")).out, 'alpha\ndelta\n');
    assert.equal((await t.run("grep -E 'a(l|m)' /d/a.txt")).out, 'alpha\ngamma\n');
    assert.equal((await t.run("grep '[[:upper:]]' /d/a.txt")).code, 1);
    assert.equal((await t.run("echo 'a.b axb' | grep -o -F a.b")).out, 'a.b\n');
    assert.equal((await t.run("printf 'beta\\nbetamax\\n' | grep -w beta")).out, 'beta\n');
    assert.equal((await t.run("printf 'beta\\nbetamax\\n' | grep -x 'beta.*'")).out, 'beta\nbetamax\n');
    assert.equal((await t.run("printf 'abab\\nabba\\n' | grep '\\(ab\\)\\1'")).out, 'abab\n');
  });
  it('-e / -f, -c -l -L -n -H -h', async () => {
    const t = await t0();
    assert.equal((await t.run('grep -e alpha -e zeta /d/a.txt /d/sub/b.txt')).out, '/d/a.txt:alpha\n/d/sub/b.txt:zeta\n');
    await t.vfs.writeFile('/pats', 'gamma\ndelta\n');
    assert.equal((await t.run('grep -n -f /pats /d/a.txt')).out, '3:gamma\n4:delta\n');
    assert.equal((await t.run('grep -c beta /d/a.txt /d/sub/b.txt')).out, '/d/a.txt:1\n/d/sub/b.txt:1\n');
    assert.equal((await t.run('grep -l zeta /d/a.txt /d/sub/b.txt')).out, '/d/sub/b.txt\n');
    assert.equal((await t.run('grep -L zeta /d/a.txt /d/sub/b.txt')).out, '/d/a.txt\n');
    assert.equal((await t.run('grep -h beta /d/a.txt /d/sub/b.txt')).out, 'beta\nbeta two\n');
  });
  it('-r with --include, a directory without -r is an error', async () => {
    const t = await t0();
    assert.equal((await t.run('grep -r beta /d')).out, '/d/a.txt:beta\n/d/sub/b.txt:beta two\n/d/sub/c.log:beta log\n');
    assert.equal((await t.run("grep -r --include='*.txt' beta /d")).out, '/d/a.txt:beta\n/d/sub/b.txt:beta two\n');
    const r = await t.run('cd /d; grep -rl beta');
    assert.equal(r.out, 'a.txt\nsub/b.txt\nsub/c.log\n');
    const e = await t.run('grep beta /d');
    assert.equal(e.code, 2);
    assert.match(e.err, /Is a directory/);
  });
  it('context -A -B -C with separators', async () => {
    const t = sh();
    await t.vfs.writeFile('/n', lines(20));
    assert.equal((await t.run("grep -A1 -e 'line 3$' -e 'line 9$' /n")).out, 'line 3\nline 4\n--\nline 9\nline 10\n');
    assert.equal((await t.run("grep -n -C1 'line 5$' /n")).out, '4-line 4\n5:line 5\n6-line 6\n');
    assert.equal((await t.run("grep -B2 'line 2$' /n")).out, 'line 1\nline 2\n');
  });
  it('binary files are reported, not printed', async () => {
    const t = sh();
    await t.vfs.writeFile('/b.bin', new Uint8Array([104, 105, 0, 1, 2, 10, 104, 105, 10]));
    const r = await t.run('grep hi /b.bin');
    assert.equal(r.out, '');
    assert.match(r.err, /binary file matches/);
    assert.equal((await t.run('grep -c -a hi /b.bin')).out, '2\n');
  });
  it('exit status: 0 match, 1 none, 2 error', async () => {
    const t = await t0();
    assert.equal((await t.run('grep alpha /d/a.txt')).code, 0);
    assert.equal((await t.run('grep omega /d/a.txt')).code, 1);
    assert.equal((await t.run('grep alpha /nope')).code, 2);
    assert.equal((await t.run('grep -qs alpha /nope /d/a.txt')).code, 0);
  });
});

describe('sort, uniq, cut, tr, head, tail, xargs', () => {
  it('sort keys, separators, -u -V -h -c -o', async () => {
    const t = sh();
    await t.vfs.writeFile('/p', 'bob,30,x\nann,25,y\ncid,30,a\ndee,4,z\n');
    assert.equal((await t.run('sort -t, -k2,2n -k1,1r /p')).out, 'dee,4,z\nann,25,y\ncid,30,a\nbob,30,x\n');
    assert.equal((await t.run('sort -t, -k2,2 -u /p')).out, 'ann,25,y\nbob,30,x\ndee,4,z\n');
    assert.equal((await t.run("printf 'v1.10\\nv1.9\\nv1.2\\n' | sort -V")).out, 'v1.2\nv1.9\nv1.10\n');
    assert.equal((await t.run("printf '2K\\n1M\\n512\\n' | sort -h")).out, '512\n2K\n1M\n');
    assert.equal((await t.run("printf 'a\\nc\\nb\\n' | sort -c")).code, 1);
    await t.run('sort -o /p /p');
    assert.equal(await t.vfs.readFile('/p', 'text'), 'ann,25,y\nbob,30,x\ncid,30,a\ndee,4,z\n');
  });
  it('uniq -d -u -i -f, and an output file', async () => {
    const t = sh();
    await t.vfs.writeFile('/u', 'a\nA\nb\nc\nc\n');
    assert.equal((await t.run('uniq -d /u')).out, 'c\n');
    assert.equal((await t.run('uniq -u /u')).out, 'a\nA\nb\n');
    assert.equal((await t.run('uniq -ci /u')).out, '      2 a\n      1 b\n      2 c\n');
    assert.equal((await t.run("printf '1 x\\n2 x\\n3 y\\n' | uniq -f1")).out, '1 x\n3 y\n');
    await t.run('uniq /u /o');
    assert.equal(await t.vfs.readFile('/o', 'text'), 'a\nA\nb\nc\n');
  });
  it('cut keeps input order, --complement, -s, --output-delimiter', async () => {
    const t = sh();
    await t.vfs.writeFile('/c', 'a:b:c:d\nnodelim\n');
    assert.equal((await t.run('cut -d: -f3,1 /c')).out, 'a:c\nnodelim\n');
    assert.equal((await t.run('cut -d: -f2 --complement -s /c')).out, 'a:c:d\n');
    assert.equal((await t.run("cut -d: -f1-2 --output-delimiter=' ' /c")).out, 'a b\nnodelim\n');
    assert.equal((await t.run("echo héllo | cut -c2-3")).out, 'él\n');
    assert.equal((await t.run("echo héllo | cut -b1-3")).out, 'hé\n');
  });
  it('tr classes, ranges, [c*], -s -d -c', async () => {
    const t = sh();
    assert.equal((await t.run("echo 'Hello World' | tr '[:lower:]' '[:upper:]'")).out, 'HELLO WORLD\n');
    assert.equal((await t.run("echo 'a1b2c3' | tr -d '0-9'")).out, 'abc\n');
    assert.equal((await t.run("echo 'a  b   c' | tr -s ' '")).out, 'a b c\n');
    assert.equal((await t.run("echo 'abcdef' | tr 'a-f' '[x*]'")).out, 'xxxxxx\n');
    assert.equal((await t.run("echo 'hi there' | tr -c '[:alpha:]\\n' '_'")).out, 'hi_there\n');
    assert.equal((await t.run("printf 'a\\tb\\n' | tr '\\t' ' '")).out, 'a b\n');
  });
  it('head/tail variants', async () => {
    const t = sh();
    await t.vfs.writeFile('/n', lines(10));
    assert.equal((await t.run('head -n -8 /n')).out, 'line 1\nline 2\n');
    assert.equal((await t.run('head -3 /n | tail -1')).out, 'line 3\n');
    assert.equal((await t.run('tail -n +9 /n')).out, 'line 9\nline 10\n');
    assert.equal((await t.run('tail -c 3 /n')).out, '10\n');
    assert.equal((await t.run('head -c 6 /n /n')).out, '==> /n <==\nline 1\n==> /n <==\nline 1');
    await t.vfs.writeFile('/nonl', 'a\nb');
    assert.equal((await t.run('tail -n 1 /nonl')).out, 'b');
    assert.equal((await t.run('cat -n /nonl')).out, '     1\ta\n     2\tb');
  });
  it('xargs: quotes, -I, -L, -0, -t', async () => {
    const t = sh();
    assert.equal((await t.run(`printf '"a b" c\\nd\\n' | xargs -n 1 echo`)).out, 'a b\nc\nd\n');
    assert.equal((await t.run(`printf 'x\\ny\\n' | xargs -I{} echo [{}]`)).out, '[x]\n[y]\n');
    assert.equal((await t.run(`printf '1 2\\n3\\n4 5\\n' | xargs -L 2 echo`)).out, '1 2 3\n4 5\n');
    const r = await t.run(`echo q | xargs -t echo`);
    assert.equal(r.err, 'echo q\n');
    assert.equal((await t.run(`printf '' | xargs echo x`)).out, '');
  });
  it('wc totals and padding', async () => {
    const t = sh();
    await t.vfs.writeFile('/a', 'one two\nthree\n');
    await t.vfs.writeFile('/b', 'x\n');
    assert.equal((await t.run('wc /a /b')).out, ' 2  3 14 /a\n 1  1  2 /b\n 3  4 16 total\n');
    assert.equal((await t.run('cat /a | wc -l')).out, '2\n');
  });
});
