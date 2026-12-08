// geas interrupts: Ctrl+C (ctx.signal + the executor's checkpoints), the worker
// client's interrupt()/kill() (a killed worker's shell comes back as it was), and the
// terminal-side runForeground that turns keypresses into those.

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';
import { createGeasClient } from '../ext/geas/src/worker/client.js';
import { setupGeasWorker } from '../ext/geas/src/worker/worker-shim.js';
import { createLoopback } from '../ext/geas/src/worker/loopback.js';
import { runForeground } from '../ext/geas/src/adapters/term.js';
import { VFS, MemoryBackend } from '../ext/vfs/index.js';

const memVfs = () => { const v = new VFS(); v._mounts.set('/', new MemoryBackend()); return v; };
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

function shell() {
  let out = '';
  const s = createShell({ vfs: memVfs(), stdout: (t) => { out += t; } });
  return { s, out: () => out };
}

// Start `src`, interrupt after `ms`, and require it to stop within a second.
async function interruptAfter(src, ms = 60) {
  const { s, out } = shell();
  const t0 = Date.now();
  const p = s.exec(src);
  await wait(ms);
  assert.equal(s.interrupt(), true);
  const r = await Promise.race([p, wait(1000).then(() => ({ hung: true }))]);
  return { r, out: out(), took: Date.now() - t0, s, outNow: out };
}

describe('interrupt — in-process shell', () => {
  for (const [name, src] of [
    ['a busy loop', 'while true; do :; done'],
    ['until', 'until false; do :; done'],
    ['seq that would never finish', 'seq 1 1000000000 > /out'],
    ['yes into a pipe', 'yes | cat > /out'],
    ['sleep', 'sleep 30'],
    ['a loop of sleeps', 'for i in 1 2 3 4; do sleep 1; done'],
    ['a loop inside $(…)', 'x=$(while true; do echo y; done)'],
    ['a loop in a function', 'f() { while :; do :; done; }; f'],
    ['a command under timeout', 'timeout 30 yes > /out'],
    ['a pipeline of loops', 'while :; do echo a; done | while read l; do :; done'],
  ]) {
    it(`stops ${name}, status 130, and the rest of the line is abandoned`, async () => {
      const { r, out } = await interruptAfter(`${src}; echo after`);
      assert.deepEqual(r, { exitCode: 130, interrupted: true });
      assert.ok(!out.includes('after'), out.slice(-40));
    });
  }

  it('$? is 130 afterwards and the shell keeps working', async () => {
    const { s, outNow } = await interruptAfter('X=1; while :; do :; done');
    await s.exec('echo "$? $X"; echo ok');
    assert.equal(outNow(), '130 1\nok\n');
  });

  it('interrupt() with nothing running says so', () => {
    const { s } = shell();
    assert.equal(s.interrupt(), false);
  });

  it('a command that swallows errors still ends the line', async () => {
    const { s, out } = shell();
    s.builtins.set('stubborn', async (argv, ctx) => {
      for (;;) { try { await ctx.stdout('x'); } catch { return 0; } }
    });
    const p = s.exec('stubborn; echo after');
    await wait(40);
    s.interrupt();
    const r = await p;
    assert.equal(r.exitCode, 130);
    assert.ok(!out().includes('after'));
  });

  // There is no default iteration cap any more (it threw after a million; Ctrl+C is the
  // way out now). A million iterations inside a test callback takes over a minute —
  // node's runner tracks every promise there — so only the opt-in cap is tested.
  it('ctx.maxWhileIters is still honoured when a host sets it', async () => {
    const s = createShell({ stdout: () => {}, maxWhileIters: 50 });
    await assert.rejects(s.exec('while :; do :; done'), /exceeded 50 iterations/);
  });

  it('timeout still times out (124) and a Ctrl+C under it is still 130', async () => {
    const { s, out } = shell();
    await s.exec('timeout 0.1 sleep 5; echo $?');
    assert.equal(out(), '124\n');
    const { r } = await interruptAfter('timeout 30 sleep 30');
    assert.equal(r.exitCode, 130);
  });

  it('seq streams: head stops it, and long runs are exact', async () => {
    const { s, out } = shell();
    await s.exec('seq 1 1000000000 | head -3; seq -s, 1 0.5 3; seq 3 -1 1');
    assert.equal(out(), '1\n2\n3\n1,1.5,2,2.5,3\n3\n2\n1\n');
  });

  it('$(…) decodes bytes', async () => {
    const { s, out } = shell();
    await s.exec('x=$(printf "h\\303\\251" | cat); echo "[$x]"');
    assert.equal(out(), '[hé]\n');
  });
});

async function workerClient(extra = {}) {
  let out = '';
  const make = () => {
    const { mainSide, workerSide } = createLoopback();
    setupGeasWorker(workerSide, { createShell });
    return mainSide;
  };
  const client = createGeasClient({
    worker: make(), vfs: memVfs(), env: { HOME: '/home' }, cwd: '/',
    onStdout: (t) => { out += t; }, onStderr: (t) => { out += t; },
    ...(extra.restart ? { spawnWorker: async () => make() } : {}),
    ...extra.opts,
  });
  await client.ready();
  return { client, out: () => out, clear: () => { out = ''; } };
}

describe('interrupt — worker client', () => {
  it('interrupt() stops the worker shell’s command line', async () => {
    const { client, out } = await workerClient();
    const p = client.exec('while :; do :; done; echo after');
    await wait(50);
    assert.equal(client.running, true);
    client.interrupt();
    const r = await p;
    assert.equal(r.exitCode, 130);
    assert.equal(r.interrupted, true);
    assert.equal(client.running, false);
    await client.exec('echo $?');
    assert.equal(out(), '130\n');
  });

  it('kill() replaces the worker; the shell is back as it was before the command', async () => {
    const { client, out, clear } = await workerClient({ restart: true });
    await client.exec('mkdir /w; cd /w; X=kept; greet() { echo "hi $1"; }; set -o pipefail');
    const p = client.exec('Y=lost; sleep 30');
    await wait(30);
    await client.kill();
    const r = await p;
    assert.deepEqual(r, { exitCode: 137, killed: true, cwd: '/w' });
    clear();
    await client.exec('pwd; echo "$X [$Y]"; greet you; set -o | grep pipefail');
    assert.match(out(), /^\/w\nkept \[\]\nhi you\npipefail\s+on\n$/);
  });

  it('kill() without spawnWorker terminates the client', async () => {
    const { client } = await workerClient();
    const p = client.exec('sleep 30');
    await wait(20);
    await client.kill();
    await assert.rejects(p, /terminated/);
    await assert.rejects(client.exec('echo'), /terminated/);
  });
});

// A terminal adapter driven by hand: type() delivers keys to whoever is listening.
function fakeAdapter() {
  const subs = new Set();
  let written = '';
  return {
    write: (t) => { written += t; },
    onInput: (cb) => { subs.add(cb); return () => subs.delete(cb); },
    type: (t) => { for (const cb of [...subs]) cb(t); },
    written: () => written,
  };
}

describe('interrupt — runForeground (the keys)', () => {
  it('Ctrl+C interrupts, echoes ^C and ends the line', async () => {
    const { client } = await workerClient();
    const a = fakeAdapter();
    const p = runForeground(client, a, 'while :; do :; done');
    await wait(40);
    a.type('\x03');
    const r = await p;
    assert.equal(r.exitCode, 130);
    assert.equal(a.written(), '^C\r\n');
  });

  it('a second Ctrl+C kills a command that ignores the first', async () => {
    // `stuck` never reaches a checkpoint — it stands in for a builtin busy computing
    const withStuck = (o) => createShell({ ...o, builtins: { stuck: () => new Promise(() => {}) } });
    const make = () => {
      const { mainSide, workerSide } = createLoopback();
      setupGeasWorker(workerSide, { createShell: withStuck });
      return mainSide;
    };
    let out = '';
    const client = createGeasClient({
      worker: make(), spawnWorker: async () => make(), vfs: memVfs(), cwd: '/',
      onStdout: (t) => { out += t; },
    });
    await client.ready();
    await client.exec('X=kept');
    const a = fakeAdapter();
    let killed = null;
    const p = runForeground(client, a, 'stuck', { onKilled: (r) => { killed = r; } });
    await wait(30);
    a.type('\x03');
    await wait(60);
    assert.equal(client.running, true);   // the interrupt couldn't land
    a.type('\x03');
    const r = await p;
    assert.equal(r.exitCode, 137);
    assert.equal(killed, r);
    assert.equal(a.written(), '^C^C\r\n');
    await client.exec('echo "alive $X"');
    assert.equal(out, 'alive kept\n');
  });

  it('Ctrl+\\ kills at once', async () => {
    const { client } = await workerClient({ restart: true });
    const a = fakeAdapter();
    const p = runForeground(client, a, 'sleep 30');
    await wait(30);
    a.type('\x1c');
    const r = await p;
    assert.equal(r.exitCode, 137);
    assert.equal(r.killed, true);
    assert.equal(a.written(), '^\\\r\n');
  });

  it('keys typed while nothing runs are left alone', async () => {
    const { client } = await workerClient();
    const a = fakeAdapter();
    await runForeground(client, a, 'echo hi');
    a.type('\x03');
    assert.equal(a.written(), '');
  });
});
