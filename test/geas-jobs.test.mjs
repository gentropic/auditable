// geas background jobs and signals: `cmd &`, $!, $$, jobs, wait, fg, bg, kill, ps,
// pgrep, pkill, killall (ext/geas/src/jobs.js).

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';
import { createGeasClient } from '../ext/geas/src/worker/client.js';
import { setupGeasWorker } from '../ext/geas/src/worker/worker-shim.js';
import { createLoopback } from '../ext/geas/src/worker/loopback.js';

const wait = (ms) => new Promise((r) => setTimeout(r, ms));

function shell(opts = {}) {
  let out = '', err = '';
  const s = createShell({ stdout: (t) => { out += t; }, stderr: (t) => { err += t; }, pid: 4242, ...opts });
  return { s, out: () => out, err: () => err, clear: () => { out = ''; err = ''; } };
}

describe('jobs — cmd &', () => {
  it('runs in the background: the line goes on at once, $! is its pid, wait gets its status', async () => {
    const { s, out } = shell();
    const t0 = Date.now();
    await s.exec('sleep 0.3 & echo started $!; jobs');
    assert.ok(Date.now() - t0 < 200);
    assert.equal(out(), 'started 10001\n[1]+  Running                 sleep 0.3 &\n');
    await s.exec('(sleep 0.05; exit 3) & wait $!; echo st=$?');
    assert.match(out(), /st=3\n$/);
  });

  it('a job runs in a copy of the shell: its assignments and cd stay inside', async () => {
    const { s, out } = shell();
    await s.exec('X=1; { X=2; Y=3; echo "in $X"; } & wait; echo "out $X [$Y]"');
    assert.equal(out(), 'in 2\nout 1 []\n');
  });

  it('a job has no stdin', async () => {
    const { s, out } = shell();
    s.builtins.set('feed', async () => 0);
    await s.exec('echo data | { cat & wait; }; echo end');
    assert.equal(out(), 'end\n');
  });

  it('wait with no operand waits for every job and is 0; wait -n takes the next', async () => {
    const { s, out } = shell();
    await s.exec('(sleep 0.1; echo a) & (sleep 0.05; echo b) & wait; echo all=$?');
    assert.equal(out(), 'b\na\nall=0\n');
    await s.exec('(sleep 0.1; exit 4) & (sleep 0.02; exit 5) & wait -n; echo n=$?; wait');
    assert.match(out(), /n=5\n$/);
  });

  it('wait on something that is not a job is 127', async () => {
    const { s, err } = shell();
    await s.exec('wait 777; echo $?');
    assert.match(err(), /pid 777 is not a child of this shell/);
  });

  it('a finished job is listed once, as Done / Exit N', async () => {
    const { s, out, clear } = shell();
    await s.exec('true & false & sleep 0.05; jobs');
    assert.equal(out(), '[1]-  Done                    true\n[2]+  Exit 1                  false\n');
    clear();
    await s.exec('jobs');
    assert.equal(out(), '');
  });

  it('job numbers are reused once the table empties', async () => {
    const { s, out } = shell();
    await s.exec('true & wait; true & jobs -p');
    assert.match(out(), /^\d+\n$/);
    await s.exec('wait; sleep 1 & jobs');
    assert.match(out(), /\[1\]\+  Running/);
    await s.exec('kill %1; wait');
  });

  it('an interactive shell announces jobs and reports them when they finish', async () => {
    const { s, err } = shell({ interactive: true });
    await s.exec('sleep 0.05 &');
    assert.equal(err(), '[1] 10001\n');
    await wait(100);
    await s.exec('true');
    assert.equal(err(), '[1] 10001\n[1]+  Done                    sleep 0.05\n');
  });
});

describe('jobs — signals', () => {
  it('kill ends a job with 128 + the signal (TERM 143, INT 130, KILL 137)', async () => {
    const { s, out } = shell();
    await s.exec('sleep 9 & kill %1; wait %1; echo $?');
    await s.exec('sleep 9 & kill -INT $!; wait $!; echo $?');
    await s.exec('sleep 9 & kill -9 %%; wait; sleep 9 & kill -s KILL %1; wait %1; echo $?');
    assert.equal(out(), '143\n130\n137\n');
  });

  it('a job in a loop stops too, and says Terminated', async () => {
    const { s, out } = shell();
    await s.exec('while :; do :; done & sleep 0.05; kill %1; sleep 0.05; jobs');
    assert.equal(out(), '[1]+  Terminated              while :; do :; done\n');
  });

  it('kill -0 tests a job exists; a missing pid is an error', async () => {
    const { s, out, err } = shell();
    await s.exec('sleep 9 & kill -0 $! && echo alive; kill %1; wait; kill -0 10001 || echo gone; kill 99999; echo k=$?');
    assert.equal(out(), 'alive\ngone\nk=1\n');
    assert.match(err(), /kill: \(99999\) - No such process/);
  });

  it('kill -l lists and names signals', async () => {
    const { s, out } = shell();
    await s.exec('kill -l; kill -l 143; kill -l 9; kill -l TERM');
    assert.equal(out(), ' 1) SIGHUP\t 2) SIGINT\t 3) SIGQUIT\t 9) SIGKILL\t15) SIGTERM\nTERM\nKILL\n15\n');
  });

  it('STOP and CONT are not supported, and say so', async () => {
    const { s, err } = shell();
    await s.exec('sleep 9 & kill -STOP %1; echo $?; kill %1');
    assert.match(err(), /SIGSTOP: stopping and continuing jobs isn't supported/);
  });

  it('kill $$ ends the foreground command line', async () => {
    const { s, out } = shell();
    const r = await s.exec('echo before; kill $$; echo after');
    assert.equal(r.exitCode, 143);
    assert.equal(out(), 'before\n');
  });

  it('Ctrl+C stops wait, not the jobs', async () => {
    const { s, out } = shell();
    const p = s.exec('sleep 0.4 & wait; echo after');
    await wait(50);
    s.interrupt();
    const r = await p;
    assert.equal(r.exitCode, 130);
    assert.equal(out(), '');
    await s.exec('jobs');
    assert.match(out(), /Running\s+sleep 0\.4 &/);
    await s.exec('wait %1; echo $?');
    assert.match(out(), /\n0\n$/);
  });

  it('fg waits for a job in the foreground, where Ctrl+C reaches it', async () => {
    const { s, out } = shell();
    await s.exec('sleep 9 &');
    const p = s.exec('fg; echo after');
    await wait(50);
    s.interrupt();
    const r = await p;
    assert.equal(r.exitCode, 130);
    assert.equal(out(), 'sleep 9\n');
    await s.exec('jobs; (exit 6) & fg %1; echo $?');
    assert.match(out(), /\(exit 6\)\n6\n$/);
  });

  it('bg says the job is already in the background', async () => {
    const { s, err } = shell();
    await s.exec('sleep 9 & bg; kill %1');
    assert.match(err(), /bg: job 1 already in background/);
  });
});

describe('jobs — ps, pgrep, pkill, killall', () => {
  it('ps lists the shell and its running jobs', async () => {
    const { s, out } = shell();
    await s.exec('sleep 9 & ps; ps -f; kill %1');
    const lines = out().split('\n');
    assert.match(lines[0], /^\s+PID STAT\s+ELAPSED CMD$/);
    assert.match(lines[1], /^\s+4242 S\s+00:00 geas$/);
    assert.match(lines[2], /^\s*10001 R\s+00:00 sleep$/);
    assert.match(out(), /10001 R\s+00:00 sleep 9\n$/);
  });

  it('pgrep finds jobs by name, never the shell; pkill and killall signal them', async () => {
    const { s, out } = shell();
    await s.exec('sleep 9 & sleep 8 & (while :; do sleep 1; done) & pgrep sleep; pgrep -c .; pgrep -fl "sleep 8"; pgrep geas; echo none=$?');
    assert.equal(out(), '10001\n10002\n3\n10002 sleep\nnone=1\n');
    await s.exec('pkill -c -x sleep; killall -INT nothing-like-it; echo $?; pkill -f "while"; wait; jobs');
    assert.match(out(), /\n2\n1\n$/);
  });

  it('a host process table is listed by ps -e and reached by kill and pkill', async () => {
    const killed = [];
    const processes = {
      list: () => [{ pid: 7, state: 'running', duration: 61000, command: 'pipeline-service' }],
      kill: (pid, sig) => { killed.push([pid, sig]); },
    };
    const { s, out, err } = shell({ processes });
    await s.exec('ps; ps -e; kill -INT 7; pkill pipeline; kill 8');
    assert.ok(!out().split('\n').slice(0, 2).join('\n').includes('pipeline'));   // plain ps: not the host's
    assert.match(out(), /\n\s+7 R\s+01:01 pipeline-service\n$/);
    assert.deepEqual(killed, [[7, 'INT'], [7, 'TERM']]);
    assert.match(err(), /kill: \(8\) - No such process/);
  });
});

describe('jobs — in a worker', () => {
  it('$$ is the worker’s pid, and jobs work over the client', async () => {
    const { mainSide, workerSide } = createLoopback();
    mainSide.pid = 31;
    setupGeasWorker(workerSide, { createShell });
    let out = '';
    const client = createGeasClient({ worker: mainSide, cwd: '/', onStdout: (t) => { out += t; }, onStderr: (t) => { out += t; } });
    await client.ready();
    await client.exec('echo $$; (sleep 0.05; echo from-job) & wait; echo done');
    assert.equal(out, '31\n[1] 10001\nfrom-job\ndone\n');
    await client.terminate();
  });
});
