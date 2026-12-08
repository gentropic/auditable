// geas `trap`: signal traps that let the command line go on, '' to ignore, EXIT and ERR,
// and what subshells, pipelines and jobs inherit (executor.js "traps", jobs.js).

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';

const wait = (ms) => new Promise((r) => setTimeout(r, ms));

function shell() {
  let out = '', err = '';
  const s = createShell({ stdout: (t) => { out += t; }, stderr: (t) => { err += t; }, pid: 77 });
  return { s, out: () => out, err: () => err };
}

describe('trap — setting, listing, resetting', () => {
  it('lists traps as commands that set them, quoting safely', async () => {
    const { s, out } = shell();
    await s.exec(`trap 'echo "it'"'"'s" $?' INT TERM; trap 'cleanup' EXIT; trap '' HUP; trap`);
    assert.equal(out(),
      "trap -- 'cleanup' EXIT\n" +
      "trap -- '' SIGHUP\n" +
      "trap -- 'echo \"it'\\''s\" $?' SIGINT\n" +
      "trap -- 'echo \"it'\\''s\" $?' SIGTERM\n");
  });

  it('trap -p SIG, trap - SIG, trap SIG; names, SIG-names and numbers', async () => {
    const { s, out } = shell();
    await s.exec("trap 'a' 2 SIGTERM 0; trap -p INT; trap - INT; trap 15; trap -p; trap -l");
    assert.equal(out(), "trap -- 'a' SIGINT\ntrap -- 'a' EXIT\n 1) SIGHUP\t 2) SIGINT\t 3) SIGQUIT\t 9) SIGKILL\t15) SIGTERM\n");
  });

  it('refuses KILL, unknown signals, and the bash-only DEBUG/RETURN', async () => {
    const { s, err } = shell();
    const r = await s.exec("trap 'x' KILL; trap 'x' NOPE; trap 'x' DEBUG; echo $?");
    assert.match(err(), /SIGKILL: cannot be trapped/);
    assert.match(err(), /NOPE: invalid signal specification/);
    assert.match(err(), /DEBUG: not supported/);
    assert.equal(r.exitCode, 0);
  });
});

describe('trap — signals', () => {
  it('Ctrl+C with an INT trap: the command ends, the trap runs with $?=130, the line goes on', async () => {
    const { s, out } = shell();
    await s.exec("trap 'echo caught $?' INT");
    const p = s.exec('sleep 5; echo after; for i in 1 2; do sleep 5; echo i=$i; done; echo end $?');
    for (let k = 0; k < 3; k++) { await wait(40); s.interrupt(); }
    const r = await p;
    assert.equal(out(), 'caught 130\nafter\ncaught 130\ni=1\ncaught 130\ni=2\nend 0\n');
    assert.equal(r.exitCode, 0);
  });

  it('a busy loop with an INT trap keeps looping; exit in the trap ends it', async () => {
    const { s, out } = shell();
    await s.exec("n=0; trap 'n=$((n+1)); [ $n -ge 2 ] && exit 9' INT");
    const p = s.exec('while :; do :; done; echo never');
    await wait(40); s.interrupt();
    await wait(40); s.interrupt();
    const r = await p;
    assert.equal(r.exitCode, 9);
    assert.equal(out(), '');
  });

  it('trap "" INT ignores Ctrl+C', async () => {
    const { s, out } = shell();
    await s.exec("trap '' INT");
    const p = s.exec('sleep 0.15; echo survived');
    await wait(30); s.interrupt();
    assert.equal((await p).exitCode, 0);
    assert.equal(out(), 'survived\n');
  });

  it('a pipeline interrupted in every stage runs the trap once', async () => {
    const { s, out } = shell();
    await s.exec("trap 'echo T' INT");
    const p = s.exec('sleep 5 | sleep 5 | sleep 5; echo after $?');
    await wait(50);
    s.interrupt();
    const r = await p;
    assert.equal(out(), 'T\nafter 130\n');
    assert.equal(r.exitCode, 0);
  });

  it('kill $$ with a TERM trap runs it and the line goes on; without, the line ends 143', async () => {
    const { s, out } = shell();
    await s.exec("trap 'echo term' TERM; kill $$; echo goes-on; trap - TERM");
    const r = await s.exec('kill $$; echo not-this');
    assert.equal(out(), 'term\ngoes-on\n');
    assert.equal(r.exitCode, 143);
  });

  it('a job keeps the signals its shell ignores, and sets its own traps', async () => {
    const { s, out } = shell();
    await s.exec("trap '' TERM; sleep 0.1 & kill %1; wait %1; echo ignored=$?");
    await s.exec("trap - TERM; ( trap 'echo job-term' TERM; sleep 5; echo job-goes-on ) & sleep 0.05; kill %1; wait %1; echo st=$?");
    assert.equal(out(), 'ignored=0\njob-term\njob-goes-on\nst=0\n');
  });
});

describe('trap — EXIT and ERR', () => {
  it('EXIT runs when the shell exits, once, with $? the exit status', async () => {
    const { s, out } = shell();
    await s.exec("trap 'echo bye $?' EXIT; echo hi");
    assert.equal(out(), 'hi\n');
    await s.exec('f() { exit 3; }; f; echo never');
    await s.exec('exit 5');
    assert.equal(out(), 'hi\nbye 3\n');
  });

  it('a subshell, $(…) and a job run their own EXIT traps, not the parent’s', async () => {
    const { s, out } = shell();
    await s.exec("trap 'echo parent' EXIT; (trap 'echo sub' EXIT; exit 4); echo st=$?; x=$(trap 'echo in-cs' EXIT; echo v); echo x=$x; (trap 'echo job' EXIT; true) & wait");
    assert.equal(out(), 'sub\nst=4\nx=v in-cs\njob\n');
  });

  it('ERR runs after a failure that is not being tested', async () => {
    const { s, out } = shell();
    await s.exec("trap 'echo ERR $?' ERR; false; true; if false; then :; fi; false || true; ! false; (exit 7); trap - ERR; false");
    assert.equal(out(), 'ERR 1\nERR 7\n');
  });

  it('ERR runs before errexit ends the script', async () => {
    const { s, out } = shell();
    const r = await s.exec("set -e; trap 'echo ERR' ERR; false; echo never");
    assert.equal(r.exitCode, 1);
    assert.equal(out(), 'ERR\n');
  });
});
