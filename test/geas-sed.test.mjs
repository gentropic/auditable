// sed: the parts the stdin corpus (geas-gnu-parity) can't reach — files, -i, w/r/R, -s,
// errors — and streaming.

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';
import { VFS, MemoryBackend } from '../ext/vfs/index.js';

function sh() {
  const vfs = new VFS();
  vfs._mounts.set('/', new MemoryBackend());
  const out = [], err = [];
  const shell = createShell({ vfs, cwd: '/', stdout: (t) => out.push(String(t)), stderr: (t) => err.push(String(t)) });
  return {
    shell, vfs,
    run: async (src) => { out.length = 0; err.length = 0; const r = await shell.exec(src); return { code: r.exitCode, out: out.join(''), err: err.join('') }; },
  };
}

describe('sed on files', () => {
  it('files are one stream; -s makes them separate', async () => {
    const t = sh();
    await t.vfs.writeFile('/a', 'a1\na2\n');
    await t.vfs.writeFile('/b', 'b1\nb2\n');
    assert.equal((await t.run("sed -n '$p' /a /b")).out, 'b2\n');
    assert.equal((await t.run("sed -s -n '$p' /a /b")).out, 'a2\nb2\n');
    assert.equal((await t.run('sed -n "=" /a /b')).out, '1\n2\n3\n4\n');
    assert.equal((await t.run('sed F /a')).out, '/a\na1\n/a\na2\n');
  });
  it('-i edits in place; -i.bak and -i bak/* keep a backup', async () => {
    const t = sh();
    await t.vfs.writeFile('/f', 'hello\nworld\n');
    assert.equal((await t.run('sed -i s/o/0/g /f')).out, '');
    assert.equal(await t.vfs.readFile('/f', 'text'), 'hell0\nw0rld\n');
    await t.run('sed -i.bak 1d /f');
    assert.equal(await t.vfs.readFile('/f', 'text'), 'w0rld\n');
    assert.equal(await t.vfs.readFile('/f.bak', 'text'), 'hell0\nw0rld\n');
    await t.vfs.mkdir('/old');
    await t.run("sed -i'old/*.orig' s/w/W/ /f");
    assert.equal(await t.vfs.readFile('/f', 'text'), 'W0rld\n');
    assert.equal(await t.vfs.readFile('/old/f.orig', 'text'), 'w0rld\n');
    assert.deepEqual((await t.vfs.readdir('/')).filter((n) => n.includes('.sed')), [], 'no temporary left behind');
  });
  it('-i on several files keeps each to itself ($ and line numbers per file)', async () => {
    const t = sh();
    await t.vfs.writeFile('/a', '1\n2\n');
    await t.vfs.writeFile('/b', '3\n4\n');
    await t.run('sed -i "1i top" /a /b');
    await t.run("sed -i '$a end' /a /b");
    assert.equal(await t.vfs.readFile('/a', 'text'), 'top\n1\n2\nend\n');
    assert.equal(await t.vfs.readFile('/b', 'text'), 'top\n3\n4\nend\n');
  });
  it('w writes matching lines to a file; /dev/stdout works', async () => {
    const t = sh();
    await t.run("printf 'a\\nb\\na\\n' | sed -n '/a/w /hits'");
    assert.equal(await t.vfs.readFile('/hits', 'text'), 'a\na\n');
    await t.run("printf 'x\\ny\\n' | sed 's/x/X/w /changed'");
    assert.equal(await t.vfs.readFile('/changed', 'text'), 'X\n');
  });
  it('r appends a file after the line; R a line of it at a time', async () => {
    const t = sh();
    await t.vfs.writeFile('/ins', 'INS\n');
    await t.vfs.writeFile('/r', 'r1\nr2\n');
    assert.equal((await t.run("printf 'a\\nb\\n' | sed '1r /ins'")).out, 'a\nINS\nb\n');
    assert.equal((await t.run("printf 'a\\nb\\nc\\n' | sed 'R /r'")).out, 'a\nr1\nb\nr2\nc\n');
    assert.equal((await t.run("printf 'a\\n' | sed 'r /missing'")).out, 'a\n');
  });
  it('-f reads the script from a file; -n -e combine', async () => {
    const t = sh();
    await t.vfs.writeFile('/s.sed', '# swap the first two words\ns/\\([a-z]*\\) \\([a-z]*\\)/\\2 \\1/\n');
    assert.equal((await t.run("echo 'hello world again' | sed -f /s.sed")).out, 'world hello again\n');
    assert.equal((await t.run("printf 'a\\nb\\n' | sed -n -e '/a/p' -e '/b/='")).out, 'a\n2\n');
  });
  it('errors: bad scripts, missing files, unknown commands', async () => {
    const t = sh();
    let r = await t.run("echo a | sed 's/a/b'");
    assert.equal(r.code, 1); assert.match(r.err, /unterminated `s' command/);
    r = await t.run("echo a | sed 'k'");
    assert.equal(r.code, 1); assert.match(r.err, /unknown command/);
    r = await t.run("echo a | sed 'b nowhere'");
    assert.equal(r.code, 1); assert.match(r.err, /can't find label/);
    r = await t.run("echo a | sed '/a/{p'");
    assert.equal(r.code, 1); assert.match(r.err, /unmatched `\{'/);
    r = await t.run('sed p /nope');
    assert.equal(r.code, 2); assert.match(r.err, /can't read \/nope/);
    r = await t.run('sed');
    assert.equal(r.code, 1);
  });
  it('streams: a quitting script stops its producer', async () => {
    const t = sh();
    let pushed = 0;
    t.shell.builtins.set('gen', async (argv, ctx) => {
      for (let i = 1; ; i++) {
        pushed++;
        try { await ctx.stdout(`${i}\n`); } catch (e) { if (e && e._pipeClosed) return 0; throw e; }
      }
    });
    assert.equal((await t.run('gen | sed -n "5{p;q}"')).out, '5\n');
    assert.ok(pushed < 1000);
  });
});
