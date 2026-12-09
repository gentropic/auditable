// geas: brace expansion (brace.js, run first in executor.js _expandWordToFields)
// and here-strings (`<<<`: lexer operator, parser redirect, executor stdin).
// Expected outputs are bash 5's.

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';
import { braceExpand } from '../ext/geas/src/brace.js';

async function run(line) {
  let out = '', err = '';
  const s = createShell({ stdout: (t) => { out += t; }, stderr: (t) => { err += t; } });
  const r = await s.exec(line);
  return { out, err, code: r.exitCode };
}

const echo = async (words) => (await run('echo ' + words)).out;

describe('brace expansion', () => {
  it('lists, with preamble and postscript, left to right', async () => {
    assert.equal(await echo('a{b,c}d'), 'abd acd\n');
    assert.equal(await echo('{a,b}{1,2}'), 'a1 a2 b1 b2\n');
    assert.equal(await echo('-{a,b}- x{,y}'), '-a- -b- x xy\n');
  });

  it('nests', async () => {
    assert.equal(await echo('{a,b{1,2}}'), 'a b1 b2\n');
    assert.equal(await echo('{{a,b},c}'), 'a b c\n');
  });

  it('integer and character sequences, steps, descending, zero padding', async () => {
    assert.equal(await echo('{1..5} {5..1} {-2..2}'), '1 2 3 4 5 5 4 3 2 1 -2 -1 0 1 2\n');
    assert.equal(await echo('{01..10..3} {-05..5..5}'), '01 04 07 10 -05 000 005\n');
    assert.equal(await echo('{a..e} {x..z..2} {e..c}'), 'a b c d e x z e d c\n');
    assert.equal(await echo('{1..3..-1} {a..c..0}'), '1 2 3 a b c\n');   // step's sign ignored, 0 = 1
    assert.equal(await echo('{a..c}{1..2}'), 'a1 a2 b1 b2 c1 c2\n');
  });

  it('quoted or escaped braces, and braces that are not an expansion, stay literal', async () => {
    assert.equal(await echo('"{a,b}" \'{a,b}\' \\{a,b} {a} {} {a,b {1..} {a..b..c}'),
      '{a,b} {a,b} {a,b} {a} {} {a,b {1..} {a..b..c}\n');
  });

  it('runs before the other expansions, so each word expands on its own', async () => {
    assert.equal((await run('x=1; y=2; echo {$x,$y}z')).out, '1z 2z\n');
    assert.equal((await run('echo {"a b",c}|cat')).out, 'a b c\n');
    assert.equal((await run('for f in {a,b}.txt; do echo $f; done')).out, 'a.txt\nb.txt\n');
    assert.equal((await run('{echo,hi}')).out, 'hi\n');
  });

  it('not in assignments, case patterns or ${…} words', async () => {
    assert.equal((await run('a={1,2}; echo "$a"')).out, '{1,2}\n');
    assert.equal((await run('case b in {a,b}) echo m;; *) echo n;; esac')).out, 'n\n');
    assert.equal((await run('echo ${u:-{a,b}}')).out, '{a,b}\n');
  });

  it('leaves a word without braces as the same parts', () => {
    const parts = [{ kind: 'lit', value: 'abc' }];
    assert.equal(braceExpand(parts)[0], parts);
  });
});

describe('here-strings', () => {
  it('feed the word plus a newline to stdin', async () => {
    assert.equal((await run('cat <<< hi')).out, 'hi\n');
    assert.equal((await run('wc -c <<< abc')).out, '4\n');
    assert.equal((await run('cat<<<nospace')).out, 'nospace\n');
  });

  it('expand the word but do not split or glob it', async () => {
    assert.equal((await run('x="a  b *"; cat <<< $x')).out, 'a  b *\n');
    assert.equal((await run('n=3; tr a-z A-Z <<< "n=$n $(echo sub)"')).out, 'N=3 SUB\n');
  });

  it('keep read in the current shell, unlike a pipe', async () => {
    assert.equal((await run('x="a b  c"; read p q r <<< "$x"; echo "$p|$q|$r"')).out, 'a|b|c\n');
  });

  it('leave heredocs and << in arithmetic alone', async () => {
    assert.equal((await run('cat <<EOF\nbody\nEOF')).out, 'body\n');
    assert.equal((await run('echo $((1<<3))')).out, '8\n');
  });
});
