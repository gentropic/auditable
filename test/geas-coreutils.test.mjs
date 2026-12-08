// The coreutils that act on the filesystem, or aren't deterministic, so can't sit in the
// GNU parity corpus: realpath readlink rmdir unlink mktemp truncate split shuf timeout yes
// rev printenv whoami uname nproc, and expr's exit statuses.

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';
import { VFS, MemoryBackend } from '../ext/vfs/index.js';

function sh(env = {}) {
  const vfs = new VFS();
  vfs._mounts.set('/', new MemoryBackend());
  const out = [], err = [];
  const shell = createShell({ vfs, cwd: '/', env, stdout: (t) => out.push(String(t)), stderr: (t) => err.push(String(t)) });
  return {
    shell, vfs,
    run: async (src) => { out.length = 0; err.length = 0; const r = await shell.exec(src); return { code: r.exitCode, out: out.join(''), err: err.join('') }; },
  };
}

describe('paths', () => {
  it('realpath normalizes, resolves against cwd, follows symlinks', async () => {
    const t = sh();
    await t.vfs.mkdir('/a'); await t.vfs.mkdir('/a/b');
    await t.vfs.writeFile('/a/b/f', 'x');
    assert.equal((await t.run('cd /a; realpath b/../b/./f')).out, '/a/b/f\n');
    assert.equal((await t.run('realpath /a/b/missing')).out, '/a/b/missing\n');
    const e = await t.run('realpath -e /a/b/missing');
    assert.equal(e.code, 1); assert.match(e.err, /No such file/);
    assert.equal((await t.run('realpath -m /no/such/../path')).out, '/no/path\n');
    assert.equal((await t.run('realpath --relative-to=/a /a/b/f')).out, 'b/f\n');
    let links = true;
    try { await t.vfs.symlink('/a/b', '/lnk'); } catch { links = false; }
    if (links) {
      assert.equal((await t.run('realpath /lnk/f')).out, '/a/b/f\n');
      assert.equal((await t.run('readlink /lnk')).out, '/a/b\n');
      assert.equal((await t.run('readlink -f /lnk/f')).out, '/a/b/f\n');
      assert.equal((await t.run('realpath -s /lnk/f')).out, '/lnk/f\n');
    }
    assert.equal((await t.run('readlink /a/b/f')).code, 1);
  });
  it('rmdir, rmdir -p, unlink', async () => {
    const t = sh();
    await t.vfs.mkdir('/x'); await t.vfs.mkdir('/x/y'); await t.vfs.mkdir('/x/y/z');
    await t.vfs.writeFile('/x/f', '1');
    const r = await t.run('rmdir /x');
    assert.equal(r.code, 1); assert.match(r.err, /Directory not empty/);
    assert.equal((await t.run('rmdir --ignore-fail-on-non-empty /x')).code, 0);
    assert.equal((await t.run('cd /; rmdir -p x/y/z')).code, 1, 'x still holds f, so -p stops there with an error');
    assert.equal(await t.vfs.exists('/x/y'), false);
    assert.equal((await t.run('unlink /x/f')).code, 0);
    assert.equal(await t.vfs.exists('/x/f'), false);
    assert.match((await t.run('unlink /x')).err, /Is a directory/);
  });
  it('mktemp makes a fresh file or directory', async () => {
    const t = sh();
    await t.vfs.mkdir('/tmp');
    const a = (await t.run('mktemp')).out.trim(), b = (await t.run('mktemp')).out.trim();
    assert.match(a, /^\/tmp\/tmp\.[A-Za-z0-9]{10}$/);
    assert.notEqual(a, b);
    assert.equal(await t.vfs.readFile(a, 'text'), '');
    const d = (await t.run('mktemp -d -p /tmp work.XXXX')).out.trim();
    assert.match(d, /^\/tmp\/work\.[A-Za-z0-9]{4}$/);
    assert.equal((await t.vfs.stat(d)).type, 'directory');
    const s = (await t.run('cd /tmp; mktemp out.XXXXXX.csv')).out.trim();
    assert.match(s, /^out\.[A-Za-z0-9]{6}\.csv$/);
    assert.match((await t.run('mktemp x.XX')).err, /too few X's/);
  });
  it('truncate sets, grows, shrinks, rounds', async () => {
    const t = sh();
    await t.vfs.writeFile('/f', 'hello world');
    await t.run('truncate -s 5 /f');
    assert.equal(await t.vfs.readFile('/f', 'text'), 'hello');
    await t.run('truncate -s +3 /f');
    assert.deepEqual([...await t.vfs.readFile('/f', 'bytes')].slice(5), [0, 0, 0]);
    await t.run('truncate -s %4 /f');
    assert.equal((await t.vfs.stat('/f')).size, 8);
    await t.run('truncate -s 1K /new');
    assert.equal((await t.vfs.stat('/new')).size, 1024);
    await t.run('truncate -c -s 10 /absent');
    assert.equal(await t.vfs.exists('/absent'), false);
  });
});

describe('split', () => {
  it('by lines, by bytes, numeric suffixes, chunks', async () => {
    const t = sh();
    await t.vfs.writeFile('/in', Array.from({ length: 25 }, (_, i) => `l${i}`).join('\n') + '\n');
    await t.run('cd /; split -l 10 in part.');
    assert.deepEqual((await t.vfs.readdir('/')).filter((n) => n.startsWith('part.')).sort(), ['part.aa', 'part.ab', 'part.ac']);
    assert.equal((await t.vfs.readFile('/part.ac', 'text')).split('\n').length - 1, 5);
    await t.run('cd /; split -b 7 -d --additional-suffix=.bin in b');
    assert.equal(await t.vfs.readFile('/b00.bin', 'text'), 'l0\nl1\nl');
    await t.run('cd /; split -n 3 in c');
    const sizes = await Promise.all(['/caa', '/cab', '/cac'].map(async (p) => (await t.vfs.stat(p)).size));
    assert.equal(sizes.reduce((a, b) => a + b), (await t.vfs.stat('/in')).size);
    const back = (await t.run('cat /part.aa /part.ab /part.ac')).out;
    assert.equal(back, await t.vfs.readFile('/in', 'text'));
  });
  it('suffixes widen past zz the GNU way', async () => {
    const t = sh();
    await t.vfs.writeFile('/in', Array.from({ length: 700 }, () => 'x').join('\n') + '\n');
    await t.run('cd /; split -l 1 in s');
    const names = (await t.vfs.readdir('/')).filter((n) => n.startsWith('s')).sort();
    assert.equal(names.length, 700);
    assert.ok(names.includes('syz') && names.includes('szaaa') && !names.includes('sza'));
  });
});

describe('shuf, yes, timeout', () => {
  it('shuf permutes; -n samples; -i ranges; -r repeats', async () => {
    const t = sh();
    const r = (await t.run('seq 50 | shuf')).out.trim().split('\n').map(Number);
    assert.deepEqual([...r].sort((a, b) => a - b), Array.from({ length: 50 }, (_, i) => i + 1));
    assert.equal((await t.run('shuf -i 1-100 -n 7')).out.trim().split('\n').length, 7);
    assert.equal(new Set((await t.run('shuf -e a b c -n 3')).out.trim().split('\n')).size, 3);
    const rep = (await t.run('shuf -r -n 20 -e x')).out;
    assert.equal(rep, 'x\n'.repeat(20));
  });
  it('yes stops when its reader does', async () => {
    const t = sh();
    assert.equal((await t.run('yes | head -n 3')).out, 'y\ny\ny\n');
    assert.equal((await t.run('yes ok go | head -n 2')).out, 'ok go\nok go\n');
  });
  it('timeout: 124 on expiry, the command\'s own status otherwise', async () => {
    const t = sh();
    const t0 = Date.now();
    assert.equal((await t.run('timeout 0.1 sleep 5')).code, 124);
    assert.ok(Date.now() - t0 < 2000);
    assert.equal((await t.run('timeout 5 true')).code, 0);
    assert.equal((await t.run('timeout 5 false')).code, 1);
    const y = await t.run('timeout 0.05 yes > /y');
    assert.equal(y.code, 124);
    assert.match((await t.run('timeout x true')).err, /invalid time interval/);
  });
});

describe('the rest', () => {
  it('rev, printenv, whoami, uname, nproc', async () => {
    const t = sh({ USER: 'arthur', HOME: '/home/a' });
    assert.equal((await t.run("printf 'abc\\nhéllo' | rev")).out, 'cba\nolléh');
    assert.equal((await t.run('printenv HOME')).out, '/home/a\n');
    assert.equal((await t.run('printenv NOPE')).code, 1);
    assert.equal((await t.run('whoami')).out, 'arthur\n');
    assert.equal((await t.run('uname')).out, 'geas\n');
    assert.match((await t.run('uname -a')).out, /^geas localhost /);
    assert.match((await t.run('nproc')).out, /^\d+\n$/);
  });
  it('expr exit statuses', async () => {
    const t = sh();
    assert.equal((await t.run('expr 2 + 2')).code, 0);
    assert.equal((await t.run('expr 2 - 2')).code, 1);
    assert.equal((await t.run('expr 1 +')).code, 2);
    assert.equal((await t.run('i=0; while [ $i -lt 3 ]; do i=$(expr $i + 1); done; echo $i')).out, '3\n');
  });
});
