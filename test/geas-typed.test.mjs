// geas typed pipes — typed columns, where (@gcu/expr), calc, sort-by,
// group-by + agg, describe, first/last per group.
import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import { createShell } from '../ext/geas/src/api.js';
import { VFS, MemoryBackend } from '../ext/vfs/index.js';
import { isTyped } from '../ext/geas/src/typed.js';

const BLOCKS = [
  'id,rock,vol,sg,fe,hole',
  '1,ore,10,3,60,0012',
  '2,waste,10,2.5,20,0013',
  '3,ore,20,3,50,0012',
  '4,ox,5,2,,0014',
  '5,waste,10,2.5,30,0013',
].join('\n') + '\n';

async function shellWith(files = {}) {
  const vfs = new VFS();
  vfs._mounts.set('/', new MemoryBackend());
  for (const [p, t] of Object.entries(files)) await vfs.writeFile(p, t);
  const out = [], err = [];
  const shell = createShell({
    vfs, env: { HOME: '/', PATH: '/bin' }, cwd: '/',
    stdout: (t) => out.push(t), stderr: (t) => err.push(String(t)),
  });
  return {
    shell,
    run: async (cmd) => { out.length = 0; err.length = 0; const r = await shell.exec(cmd + '\n'); return r.exitCode; },
    text: () => out.map(String).join(''),
    err: () => err.join(''),
    // the last typed value the pipeline handed the terminal
    typed: () => { for (let i = out.length - 1; i >= 0; i--) if (isTyped(out[i])) return out[i]; return null; },
  };
}

describe('typed columns', () => {
  it('from-csv infers number columns and stores real numbers', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv /b.csv');
    const v = t.typed().value;
    assert.deepEqual(v.types, ['number', 'string', 'number', 'number', 'number', 'string']);
    assert.equal(v.rows[1][3], 2.5);
    assert.equal(v.rows[3][4], null);          // a blank number is null
    assert.equal(v.rows[0][5], '0012');        // a leading-zero integer is an ID: text
  });

  it('--raw keeps every column text', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv --raw /b.csv');
    assert.ok(t.typed().value.types.every((x) => x === 'string'));
    assert.equal(t.typed().value.rows[0][2], '10');
  });

  it('CSV round-trips unchanged through the typed table', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv /b.csv | to-csv');
    assert.equal(t.text(), BLOCKS);
  });

  it('-d reads another delimiter', async () => {
    const t = await shellWith({ '/b.tsv': 'a\tb\n1\tx\n' });
    await t.run('from-csv -d tab /b.tsv | to-csv');
    assert.equal(t.text(), 'a,b\n1,x\n');
  });

  it('display right-aligns number columns', async () => {
    const t = await shellWith({ '/b.csv': 'name,x\na,1\nbb,100\n' });
    await t.run('from-csv /b.csv | display');
    const lines = t.text().split('\n');
    assert.equal(lines[2], 'a       1');
    assert.equal(lines[3], 'bb    100');
  });
});

describe('where (@gcu/expr)', () => {
  it('and / or / text literals', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | where 'rock == "ore" and fe > 55' | select id`);
    assert.deepEqual(t.typed().value.rows, [[1]]);
  });

  it('between, in, blanks', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | where 'fe between 25 and 55' | select id`);
    assert.deepEqual(t.typed().value.rows, [[3], [5]]);
    await t.run(`from-csv /b.csv | where 'rock in ("ox", "waste")' | select id`);
    assert.deepEqual(t.typed().value.rows, [[2], [4], [5]]);
    await t.run(`from-csv /b.csv | where 'isblank(fe)' | select id`);
    assert.deepEqual(t.typed().value.rows, [[4]]);
  });

  it('an unknown column is an error that names it, with a quoting hint', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    const code = await t.run(`from-csv /b.csv | where 'rock == ore'`);
    assert.equal(code, 2);
    assert.match(t.err(), /no column "ore" \(a text value needs quotes: "ore"\)/);
  });

  it('works on CSV text from a non-typed producer', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`cat /b.csv | where 'vol >= 20' | select id`);
    assert.deepEqual(t.typed().value.rows, [[3]]);
  });
});

describe('calc', () => {
  it('adds columns, in any order, reading each other', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | calc 'metal = ton * fe / 100' 'ton = vol * sg' | select id ton metal`);
    const v = t.typed().value;
    assert.deepEqual(v.rows[0], [1, 30, 18]);
    assert.deepEqual(v.types, ['number', 'number', 'number']);
    assert.equal(v.rows[3][2], null);            // blank fe → blank metal
  });

  it('replaces a column with the same name', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | calc 'fe = fe / 100' | select fe | first 1`);
    assert.deepEqual(t.typed().value.rows, [[0.6]]);
  });

  it('text and boolean results', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | calc 'rich = fe > 40' | select rich | first 2 | to-csv`);
    assert.equal(t.text(), 'rich\ntrue\nfalse\n');
  });

  it('a bad spec or expression fails loudly', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    assert.equal(await t.run(`from-csv /b.csv | calc 'x fe'`), 2);
    assert.match(t.err(), /expected NAME = EXPR/);
    assert.equal(await t.run(`from-csv /b.csv | calc 'x = nope * 2'`), 2);
    assert.match(t.err(), /x: no column "nope"/);
  });
});

describe('sort-by', () => {
  it('numbers sort as numbers, blanks last either way', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv /b.csv | sort-by fe | select id');
    assert.deepEqual(t.typed().value.rows.flat(), [2, 5, 3, 1, 4]);
    await t.run('from-csv /b.csv | sort-by fe -r | select id');
    assert.deepEqual(t.typed().value.rows.flat(), [1, 3, 5, 2, 4]);
  });

  it('several keys, per-key direction, stable', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv /b.csv | sort-by rock vol:desc | select id');
    assert.deepEqual(t.typed().value.rows.flat(), [3, 1, 4, 2, 5]);
  });

  it('an unknown column is an error', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    assert.equal(await t.run('from-csv /b.csv | sort-by nope'), 2);
    assert.match(t.err(), /no column "nope"/);
  });
});

describe('group-by + agg', () => {
  it('one row per group, first-appearance order', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | calc 'ton = vol * sg' | group-by rock | agg n=count 'ton=sum(ton)' 'fe=wmean(fe, ton)' 'max_fe=max(fe)'`);
    const v = t.typed().value;
    assert.deepEqual(v.columns, ['rock', 'n', 'ton', 'fe', 'max_fe']);
    assert.deepEqual(v.types, ['string', 'number', 'number', 'number', 'number']);
    assert.deepEqual(v.rows[0], ['ore', 2, 90, (30 * 60 + 60 * 50) / 90, 60]);
    assert.deepEqual(v.rows[1], ['waste', 2, 50, 25, 30]);
    assert.deepEqual(v.rows[2], ['ox', 1, 10, null, null]);
  });

  it('agg without group-by reduces the whole table', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | agg count 'count(fe)' 'mean(fe)' 'median(fe)' 'nunique(rock)'`);
    const v = t.typed().value;
    assert.deepEqual(v.columns, ['count', 'count_fe', 'mean_fe', 'median_fe', 'nunique_rock']);
    assert.deepEqual(v.rows, [[5, 4, 40, 40, 3]]);
  });

  it('agg takes expressions', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | group-by rock | agg 'metal=sum(vol * sg * fe / 100)' | first 1`);
    assert.deepEqual(t.typed().value.rows, [['ore', 48]]);
  });

  it('several keys', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | group-by rock hole | agg n=count`);
    assert.deepEqual(t.typed().value.rows, [['ore', '0012', 2], ['waste', '0013', 2], ['ox', '0014', 1]]);
  });

  it('group-by keeps the rows, brought together by group; where and calc keep the grouping', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run(`from-csv /b.csv | group-by rock | where 'vol >= 10' | agg n=count`);
    assert.deepEqual(t.typed().value.rows, [['ore', 2], ['waste', 2]]);
    await t.run('from-csv /b.csv | group-by rock | select id');
    assert.deepEqual(t.typed().value.rows.flat(), [1, 3, 2, 5, 4]);
  });

  it('first N per group', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv /b.csv | sort-by fe -r | group-by rock | first 1 | select rock id');
    assert.deepEqual(t.typed().value.rows, [['ore', 1], ['waste', 5], ['ox', 4]]);
  });

  it('a bad agg spec fails loudly', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    assert.equal(await t.run(`from-csv /b.csv | agg 'mode(fe)'`), 2);
    assert.match(t.err(), /FN one of/);
    assert.equal(await t.run(`from-csv /b.csv | agg 'wmean(fe)'`), 2);
    assert.match(t.err(), /two arguments/);
  });
});

describe('describe', () => {
  it('summarises the number columns', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv /b.csv | select fe vol | describe');
    const v = t.typed().value;
    assert.deepEqual(v.columns, ['stat', 'fe', 'vol']);
    assert.deepEqual(v.rows.map((r) => r[0]), ['count', 'mean', 'std', 'min', '25%', '50%', '75%', 'max']);
    const fe = Object.fromEntries(v.rows.map((r) => [r[0], r[1]]));
    assert.equal(fe.count, 4);
    assert.equal(fe.mean, 40);
    assert.ok(Math.abs(fe.std - Math.sqrt(1000 / 3)) < 1e-12);
    assert.equal(fe['25%'], 27.5);
    assert.equal(fe['75%'], 52.5);
  });

  it('a table without numbers gets count / unique / top / freq', async () => {
    const t = await shellWith({ '/b.csv': BLOCKS });
    await t.run('from-csv /b.csv | select rock | describe');
    assert.deepEqual(t.typed().value.rows, [['count', 5], ['unique', 3], ['top', 'ore'], ['freq', 2]]);
  });
});
