// GeasClient — the main-thread facade around a worker-hosted shell.
//
//   const client = createGeasClient({
//     worker,                          // Worker-like: postMessage + onmessage / addEventListener
//     spawnWorker,                     // optional: async () => a fresh Worker-like (enables kill → restart)
//     vfs,                             // @gcu/vfs instance (lives on main)
//     env, cwd,                        // initial shell env / cwd
//     onStdout, onStderr, onBlock,     // optional output sinks (defaults log to console)
//   });
//
//   await client.ready();              // resolves once the worker has init-done'd
//   const { exitCode } = await client.exec('ls /home | grep arthur');
//   client.interrupt();                // Ctrl+C: the running command line stops (status 130)
//   await client.kill();               // the command won't stop: kill the worker, start a new one
//   await client.terminate();          // tears the worker down
//
// The client owns the VFS service-side of the RPC. It manages exec IDs so
// concurrent exec calls can be tracked (the worker serialises them one at
// a time — concurrency is a future concern; for v0 a second exec() while
// one's in flight queues client-side).
//
// Interrupting. interrupt() asks the worker's shell to stop the foreground command; the
// shell stops itself at its next checkpoint (stream.js, "interrupts"). A builtin stuck
// in pure computation never reaches one, and nothing can stop JavaScript from outside —
// so kill() terminates the worker and, given `spawnWorker`, starts a fresh one. The new
// shell gets back the state the old one reported after its last finished command line
// (variables, functions, options, cwd): the shell as it was before the command that
// had to be killed.

import { serveVFS } from './vfs-proxy.js';
import { serveHost } from './host-proxy.js';

export function createGeasClient(opts) {
  const {
    vfs,
    env = {},
    cwd = '/',
    spawnWorker = null,
    onStdout = (t) => { /* default: drop */ },
    onStderr = (t) => { /* default: drop */ },
    onBlock  = (b) => { /* default: render text fallback */ onStdout(b.text); },
    // Interactive read handler. Called when the worker requests input
    // for a `read` builtin. Shape: ({prompt, silent, nChars, delim,
    // timeout, raw}) => Promise<{line?, eof?, timeout?}>.
    //
    // If null, the client posts an EOF reply for every request so
    // `read` returns 1 — matches "no terminal attached" semantics for
    // pure-programmatic clients that haven't wired an adapter.
    onWantInput = null,
    // Optional host-RPC handler: (member, args) => Promise<value>. When set,
    // worker-hosted builtins can call back into this realm (e.g. to install a
    // code extension whose surfaces must register in the shell). Left unset
    // for pure/headless clients — the worker then sees no host bridge.
    host = null,
  } = opts;
  let worker = opts.worker;
  if (!worker) throw new Error('createGeasClient: opts.worker is required');

  let stopServe = () => {};
  let stopHost = () => {};

  // Track pending exec promises by id.
  let nextExecId = 0;
  const pendingExecs = new Map();
  let initResolve = null;
  let initPromise = null;
  // Last known working directory of the worker-hosted shell. Updated
  // from every `done` message so a host REPL can render a cwd-aware
  // prompt without round-tripping a `pwd`.
  let lastCwd = cwd;
  // The rest of the shell's state, as reported after its last finished command line —
  // what a restarted shell starts from.
  let lastState = null;
  // How many `read`s are waiting on the host's line editor right now (a key handler
  // leaves Ctrl+C's echo to the editor then).
  let reading = 0;

  const handler = (e) => {
    const msg = e && e.data !== undefined ? e.data : e;
    if (!msg || typeof msg.type !== 'string') return;
    switch (msg.type) {
      case 'init-done':
        initResolve();
        return;
      case 'stdout':
        onStdout(msg.text || '');
        return;
      case 'stderr':
        onStderr(msg.text || '');
        return;
      case 'block':
        onBlock({ kind: msg.kind, value: msg.value, text: msg.text });
        return;
      case 'done': {
        // The worker reports cwd (and its state) on both success and error paths.
        if (typeof msg.cwd === 'string') lastCwd = msg.cwd;
        if (msg.state) lastState = msg.state;
        const slot = pendingExecs.get(msg.id);
        if (!slot) return;
        pendingExecs.delete(msg.id);
        if (msg.error) slot.reject(new Error(msg.error));
        else slot.resolve({ exitCode: msg.exitCode, cwd: msg.cwd, interrupted: !!msg.interrupted });
        return;
      }
      case 'want-input': {
        // Route to the host's handler (typically a line editor over
        // the terminal adapter). If no handler is wired, reply EOF so
        // the worker's `read` falls back to "no input available."
        const reqId = msg.requestId;
        const lineOpts = msg.opts || {};
        const w = worker;
        (async () => {
          if (typeof onWantInput !== 'function') {
            w.postMessage({ type: 'input-eof', requestId: reqId });
            return;
          }
          reading++;
          try {
            const res = await onWantInput(lineOpts);
            if (!res) {
              w.postMessage({ type: 'input-eof', requestId: reqId });
            } else if (res.timeout) {
              w.postMessage({ type: 'input-timeout', requestId: reqId });
            } else if (res.eof) {
              w.postMessage({ type: 'input-eof', requestId: reqId });
            } else {
              w.postMessage({
                type: 'input-line',
                requestId: reqId,
                line: typeof res.line === 'string' ? res.line : '',
              });
            }
          } catch {
            w.postMessage({ type: 'input-eof', requestId: reqId });
          } finally {
            reading--;
          }
        })();
        return;
      }
      // vfs-call is handled by serveVFS's own listener attached above.
    }
  };

  // Wire a worker: serve the VFS and host bridge over it, listen, and init its shell.
  const start = (state) => {
    stopServe = vfs ? serveVFS(worker, vfs) : (() => {});
    stopHost = typeof host === 'function' ? serveHost(worker, host) : (() => {});
    initPromise = new Promise((r) => { initResolve = r; });
    _wcAttach(worker, handler);
    worker.postMessage({
      type: 'init',
      env: state && state.env ? state.env : env,
      cwd: lastCwd,
      functions: state ? state.functions : undefined,
      options: state ? state.options : undefined,
      readonly: state ? state.readonly : undefined,
      aliases: state ? state.aliases : undefined,
      pid: typeof worker.pid === 'number' ? worker.pid : undefined,
      host: typeof host === 'function',
    });
  };
  const stop = async () => {
    stopServe();
    stopHost();
    _wcDetach(worker, handler);
    if (typeof worker.terminate === 'function') {
      try { await worker.terminate(); } catch { /* ignore */ }
    }
  };
  start(null);

  // Serialise execs: queue them client-side so the worker only sees one at
  // a time. Simpler than expecting the worker to maintain a queue.
  let execChain = Promise.resolve({ exitCode: 0 });
  let terminated = false;
  let running = 0;

  return {
    ready: () => initPromise,

    // Last-known working directory of the worker shell. Updated after
    // every exec; a REPL host reads this to draw a cwd-aware prompt.
    get cwd() { return lastCwd; },
    // True while a command line is running in the worker.
    get running() { return running > 0; },
    // True while a `read` is waiting on the host's line editor.
    get reading() { return reading > 0; },
    // Whether kill() brings a new shell up (spawnWorker was given).
    get canRestart() { return typeof spawnWorker === 'function'; },

    exec(source) {
      if (terminated) return Promise.reject(new Error('geas: client terminated'));
      const next = execChain.then(async () => {
        // Re-check after awaiting the prior exec — terminate may have fired
        // while we were queued, in which case we should reject rather than
        // post a message that nothing is listening for.
        if (terminated) throw new Error('geas: client terminated');
        await initPromise;
        if (terminated) throw new Error('geas: client terminated');
        const id = nextExecId++;
        const p = new Promise((resolve, reject) => {
          pendingExecs.set(id, { resolve, reject });
        });
        running++;
        worker.postMessage({ type: 'exec', id, source });
        try { return await p; } finally { running--; }
      });
      // Chain so the next exec waits for this one to finish — but don't
      // propagate errors through the chain (an individual failure shouldn't
      // poison subsequent execs).
      execChain = next.catch(() => ({ exitCode: 1 }));
      return next;
    },

    // Ctrl+C: stop the running command line (the shell stops at its next checkpoint).
    interrupt() { if (!terminated) worker.postMessage({ type: 'interrupt' }); },

    // Kill the worker — the command line in it won't stop. With spawnWorker a fresh
    // shell comes up with the state of the last finished command line, and the killed
    // exec resolves { exitCode: 137, killed: true }; without, the client is terminated.
    async kill() {
      if (terminated) return;
      if (typeof spawnWorker !== 'function') { await this.terminate(); return; }
      await stop();
      for (const [, slot] of pendingExecs) slot.resolve({ exitCode: 137, killed: true, cwd: lastCwd });
      pendingExecs.clear();
      reading = 0;
      worker = await spawnWorker();
      start(lastState);
      await initPromise;
    },

    input(text) { if (!terminated) worker.postMessage({ type: 'input', text }); },
    resize(cols, rows) { if (!terminated) worker.postMessage({ type: 'resize', cols, rows }); },

    async terminate() {
      terminated = true;
      await stop();
      // Reject any execs that have already registered themselves so callers
      // don't hang waiting for a reply that will never arrive.
      for (const [, slot] of pendingExecs) {
        slot.reject(new Error('geas: client terminated'));
      }
      pendingExecs.clear();
    },
  };
}

// ── transport helpers (same shape as vfs-proxy.js) ──
function _wcAttach(target, handler) {
  if (typeof target.addEventListener === 'function') {
    target.addEventListener('message', handler);
  } else if (typeof target.on === 'function') {
    target.on('message', (data) => handler({ data }));
  } else if ('onmessage' in target) {
    const prior = target.onmessage;
    target.onmessage = (e) => { handler(e); if (prior) prior(e); };
  } else {
    throw new Error('createGeasClient: worker has no message-listener surface');
  }
}
function _wcDetach(target, handler) {
  if (typeof target.removeEventListener === 'function') {
    target.removeEventListener('message', handler);
  } else if (typeof target.off === 'function') {
    target.off('message', handler);
  }
}
