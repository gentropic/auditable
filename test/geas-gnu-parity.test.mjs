// geas vs GNU: a corpus of (command, args, stdin) → stdout + exit status recorded from
// GNU sed 4.9, grep 3.0, diffutils cmp and coreutils 8.32, replayed through geas's builtins
// (an entry may carry files, created in the VFS before it runs). Every entry
// was identical when recorded; a difference here is a regression (or a case to re-record,
// on purpose). To add cases: run them through both and record the GNU side.

import { describe, it } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { createShell } from '../ext/geas/src/api.js';
import { VFS, MemoryBackend } from '../ext/vfs/index.js';

const corpus = JSON.parse(fs.readFileSync(new URL('./fixtures/geas-gnu-parity.json', import.meta.url), 'utf8'));

async function runBuiltin(cmd, args, input, files) {
  const vfs = new VFS();
  vfs._mounts.set('/', new MemoryBackend());
  for (const [p, c] of Object.entries(files || {})) await vfs.writeFile('/' + p, c);
  const out = [];
  let ctx;
  const shell = createShell({ vfs, cwd: '/', stdout: (t) => out.push(String(t)), stderr: () => {} });
  shell.builtins.set('__ctx', async (_argv, c) => { ctx = c; return 0; });
  await shell.exec('__ctx');
  const code = await shell.builtins.get(cmd)([cmd, ...args], { ...ctx, stdin: input });
  return { out: out.join(''), code };
}

describe('GNU parity corpus', () => {
  const byCmd = new Map();
  for (const c of corpus) { if (!byCmd.has(c[0])) byCmd.set(c[0], []); byCmd.get(c[0]).push(c); }
  for (const [cmd, cases] of byCmd) {
    it(`${cmd}: ${cases.length} cases match GNU`, async () => {
      const fails = [];
      for (const [, args, input, want, status, files] of cases) {
        const r = await runBuiltin(cmd, args, input, files);
        if (r.out !== want || r.code !== status) fails.push(`${cmd} ${JSON.stringify(args)} <<< ${JSON.stringify(input)}\n   want (${status}) ${JSON.stringify(want)}\n   got  (${r.code}) ${JSON.stringify(r.out)}`);
      }
      assert.equal(fails.length, 0, fails.join('\n'));
    });
  }
});
