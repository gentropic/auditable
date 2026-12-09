// geas: unset, readonly, alias / unalias, type, [[ ]] — and the fixes that came with them:
// case patterns honour quoting, $(…) is a real subshell (builtins-vars.js, vars.js,
// cond.js, parser.js _expandAlias / parseCondCommand, executor.js _execCond).

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';
import { VFS, MemoryBackend } from '../ext/vfs/index.js';

function shell(opts = {}) {
  let out = '', err = '';
  const s = createShell({ stdout: (t) => { out += t; }, stderr: (t) => { err += t; }, ...opts });
  return { s, out: () => out, err: () => err, clear: () => { out = ''; err = ''; } };
}

// Run each line separately (aliases take effect from the next line, as in bash).
async function lines(s, ...ls) {
  let r;
  for (const l of ls) r = await s.exec(l);
  return r;
}

describe('readonly', () => {
  it('refuses every way of assigning, with bash\'s message and status 1; the line goes on', async () => {
    const { s, out, err } = shell();
    await s.exec('readonly x=1; x=2; echo "a $? $x"; echo y | { read x; echo "b $?"; }; for x in 1; do :; done; echo "c $?"');
    await s.exec('readonly u; : ${u:=9}; echo "d $?"; local_test() { local x=5; }; local_test; echo "e $?"; echo $((x=4)); echo "f $? $x"');
    // the refused `local x` must not cost x its readonly mark when the function returns
    assert.equal(out(), 'a 1 1\nb 1\nc 1\nd 1\ne 1\nf 1 1\n');
    assert.match(err(), /^geas: x: readonly variable\n/);
  });

  it('a prefix assignment to a readonly name stops the command from running', async () => {
    const { s, out, err } = shell();
    const r = await s.exec('readonly x=1; x=2 echo ran');
    assert.equal(out(), '');
    assert.equal(r.exitCode, 1);
    assert.equal(err(), 'geas: x: readonly variable\n');
  });

  it('unset refuses it; readonly NAME=VALUE twice refuses; readonly NAME marks an unset name', async () => {
    const { s, out, err } = shell();
    await s.exec('readonly x=1; unset x; echo "$? $x"; readonly x=2; echo "$?"; readonly y; y=3; echo "${y-unset}"');
    assert.equal(out(), '1 1\n1\nunset\n');
    assert.match(err(), /unset: x: cannot unset: readonly variable/);
    assert.match(err(), /readonly: x: readonly variable/);
  });

  it('readonly / readonly -p list re-enterable commands, sorted', async () => {
    const { s, out } = shell();
    await s.exec(`readonly b="it's" a=1 c; readonly -p`);
    assert.equal(out(), "readonly a='1'\nreadonly b='it'\\''s'\nreadonly c\n");
  });

  it('subshells, $(…) and pipeline stages keep the mark', async () => {
    const { s, out } = shell();
    await s.exec('readonly x=1; (x=2; echo "s $?"); y=$(x=3; echo "$?"); echo "c $y"; echo z | { x=4; echo "p $?"; }');
    assert.equal(out(), 's 1\nc 1\np 1\n');
  });

  it('a readonly local goes away when its function returns', async () => {
    const { s, out } = shell();
    await s.exec('x=outer; f() { local x=in; readonly x; x=no; echo "$x"; }; f; x=after; echo "$x"');
    assert.equal(out(), 'in\nafter\n');
  });

  it('a restarted shell gets its readonly names and aliases back (snapshot)', async () => {
    const { s } = shell();
    await s.exec("readonly v=1; alias hi='echo hello'");
    const snap = s.snapshot();
    assert.deepEqual(snap.readonly, ['v']);
    assert.deepEqual(snap.aliases, { hi: 'echo hello' });
    const { s: s2, out, err } = shell(snap);
    await lines(s2, 'v=2; echo $v', 'hi');
    assert.equal(out(), '1\nhello\n');
    assert.match(err(), /v: readonly variable/);
  });
});

describe('unset', () => {
  it('removes variables; a function when no variable has the name; -v / -f choose', async () => {
    const { s, out } = shell();
    await s.exec('a=1; f() { :; }; unset a f; echo "${a-gone}"; type -t f; echo "$?"');
    await s.exec('g=1; g() { :; }; unset -f g; echo "$g"; type -t g; unset -v g; echo "${g-gone}"');
    assert.equal(out(), 'gone\n1\n1\ngone\n');
  });

  it('bad identifiers are status 1; a missing name is fine; unknown flags are status 2', async () => {
    const { s, out, err } = shell();
    await s.exec('unset 1x; echo $?; unset nothere; echo $?; unset -q x; echo $?');
    assert.equal(out(), '1\n0\n2\n');
    assert.match(err(), /unset: `1x': not a valid identifier/);
  });
});

describe('alias / unalias', () => {
  it('expands at the start of a command, keeps the rest of the words, from the next line on', async () => {
    const { s, out, err } = shell();
    await lines(s, "alias ll='echo LL'; ll", 'll a b');
    assert.equal(out(), 'LL a b\n');
    assert.match(err(), /ll: command not found/);
  });

  it('an alias can name the command it shadows, chain to another, and a trailing blank checks the next word', async () => {
    const { s, out } = shell();
    await lines(s, "alias echo='echo [e]'; alias ll='echo ll'; alias run='command '; alias x='echo X'",
      'll 1', 'run x 2');
    // ll → echo ll → echo [e] ll. run x → command echo X: x expanded (run ends in a blank),
    // and the echo it produced is an argument of `command`, not a command word, so it
    // isn't expanded again — as in bash.
    assert.equal(out(), '[e] ll 1\nX 2\n');
  });

  it('quoting or escaping the word skips the alias; after an assignment it still expands', async () => {
    const { s, out } = shell();
    await lines(s, "alias say='echo said'", "\\say 1; 'say' 2; V=1 say 3", 'say $V');
    assert.match(out(), /said 3\n/);
    assert.ok(!out().includes('said 1') && !out().includes('said 2'));
  });

  it('alias lists and shows; unalias removes; -a clears; missing names are status 1', async () => {
    const { s, out, err } = shell();
    await s.exec("alias b='it'\\''s' a='x y'; alias; alias a; alias nope; echo $?");
    await s.exec('unalias a; alias; unalias nope; echo $?; unalias -a; alias; echo done');
    assert.equal(out(),
      "alias a='x y'\nalias b='it'\\''s'\nalias a='x y'\n1\n" +
      "alias b='it'\\''s'\n1\ndone\n");
    assert.match(err(), /alias: nope: not found/);
    assert.match(err(), /unalias: nope: not found/);
  });

  it('an alias can expand to a compound command or a list', async () => {
    const { s, out } = shell();
    await lines(s, "alias both='echo one; echo two'; alias cond='if true; then echo yes; fi'", 'both', 'cond');
    assert.equal(out(), 'one\ntwo\nyes\n');
  });
});

describe('type and command -v / -V', () => {
  it('answers in the shell\'s order: alias, keyword, function, builtin', async () => {
    const { s, out, err } = shell();
    await lines(s, "alias ll='ls -l'; greet() { echo hi; }",
      'type ll if greet echo nope; echo "$?"', 'type -t ll if greet echo nope; echo "$?"');
    assert.equal(out(),
      "ll is aliased to `ls -l'\nif is a shell keyword\ngreet is a function\ngreet() { echo hi; }\necho is a shell builtin\n1\n" +
      'alias\nkeyword\nfunction\nbuiltin\n1\n');
    assert.match(err(), /type: nope: not found/);
  });

  it('type -a lists every match', async () => {
    const { s, out } = shell();
    await lines(s, "alias echo='echo !'; echo() { :; }", 'type -a -t echo');
    assert.equal(out(), 'alias\nfunction\nbuiltin\n');
  });

  it('command -v prints an alias as its definition; -V says what a name is', async () => {
    const { s, out } = shell();
    await lines(s, "alias ll='ls -l'", 'command -v ll echo; command -v if; command -V ll; command -V for; command -v nope; echo $?');
    assert.equal(out(), "alias ll='ls -l'\nif\nll is aliased to `ls -l'\nfor is a shell keyword\n1\n");
  });
});

describe('[[ ]]', () => {
  it('no word splitting or globbing; == and != match a glob pattern, quoted parts literal', async () => {
    const { s, out } = shell();
    await s.exec('a="foo bar.txt"; [[ $a == *.txt ]] && echo 1; [[ $a == "*.txt" ]] || echo 2; [[ $a != *.csv ]] && echo 3; p="*.txt"; [[ $a == $p ]] && echo 4; [[ $a == "$p" ]] || echo 5');
    assert.equal(out(), '1\n2\n3\n4\n5\n');
  });

  it('=~ is an extended regex; the match and groups go in BASH_REMATCH, BASH_REMATCH_N', async () => {
    const { s, out } = shell();
    await s.exec('v=abc123; [[ $v =~ ^([a-z]+)([0-9]+)$ ]] && echo "$BASH_REMATCH $BASH_REMATCH_1 $BASH_REMATCH_2"');
    await s.exec('[[ a.c =~ "a.c" ]] && echo lit; [[ abc =~ "a.c" ]] || echo notlit; [[ x =~ [[:alpha:]] ]] && echo cls');
    await s.exec('[[ zzz =~ a(b) ]]; echo "${BASH_REMATCH-none} ${BASH_REMATCH_1-none}"');
    assert.equal(out(), 'abc123 abc 123\nlit\nnotlit\ncls\nnone none\n');
  });

  it('&& || ! ( ), newlines inside, and && after ]]', async () => {
    const { s, out } = shell();
    await s.exec('[[ ( -n x && ! -z y ) || -z x ]] && echo a; [[ ! ( -n x ) ]] || echo a2\n[[ 1 -eq 2 ||\n  -n y ]] && echo b');
    assert.equal(out(), 'a\na2\nb\n');
  });

  it('numbers are arithmetic; < > compare strings; -v tests a variable', async () => {
    const { s, out } = shell();
    await s.exec('n=3; [[ n*2 -eq 6 ]] && echo 1; [[ 10 -gt 9 ]] && echo 2; [[ 10 < 9 ]] && echo 3; [[ b > a ]] && echo 4');
    await s.exec('e=; [[ -v e ]] && echo 5; [[ -v nope ]] || echo 6');
    assert.equal(out(), '1\n2\n3\n4\n5\n6\n');
  });

  it('file tests reach the VFS', async () => {
    const vfs = new VFS();
    vfs._mounts.set('/', new MemoryBackend());
    await vfs.writeFile('/a.txt', 'hi');
    await vfs.mkdir('/d');
    const { s, out } = shell({ vfs });
    await s.exec('[[ -f a.txt && -s a.txt && -d d && ! -e nope ]] && echo ok; [[ -f d ]] || echo notfile');
    assert.equal(out(), 'ok\nnotfile\n');
  });

  it('a bad regex is status 2 with a message', async () => {
    const { s, out, err } = shell();
    await s.exec('[[ x =~ ( ]]; echo $?');
    assert.equal(out(), '2\n');
    assert.match(err(), /\[\[: .*bad regular expression/);
  });

  it('parse errors are reported, not run', async () => {
    const { s } = shell();
    await assert.rejects(s.exec('[[ -n x'), /expected "\]\]"/);
  });
});

describe('fixes that came with these', () => {
  it('case patterns honour quoting: "*" matches only a star', async () => {
    const { s, out } = shell();
    await s.exec('for w in foo "*"; do case $w in "*") echo "star:$w";; *) echo "any:$w";; esac; done');
    assert.equal(out(), 'any:foo\nstar:*\n');
  });

  it('$(…) is a subshell: its assignments and functions stay inside', async () => {
    const { s, out } = shell();
    await s.exec('y=$(z=9; f() { :; }; echo $z); echo "[$y][${z-unset}]"; type -t f || echo nofn');
    assert.equal(out(), '[9][unset]\nnofn\n');
  });

  it('test / [ learned -v, == and < >', async () => {
    const { s, out } = shell();
    await s.exec('a=1; [ -v a ] && echo 1; [ x == x ] && echo 2; [ a "<" b ] && echo 3; test b ">" a && echo 4');
    assert.equal(out(), '1\n2\n3\n4\n');
  });

  it('export -p lists quoted', async () => {
    const { s, out } = shell({ env: {} });
    await s.exec(`export B="it's" A=1; export -p`);
    assert.equal(out(), "export A='1'\nexport B='it'\\''s'\n");
  });
});
