#!/usr/bin/env node
// A long count in StarStereo 93 keeps the window alive, and Esc stops it (win/main.c count_progress): STAR93 started on
// a large dataset, listening (/LISTEN: its pipe, \\.\pipe\starstereo-PID, takes the console's lines), told to contour
// by kernel density; while it counts, the status line is photographed and Esc posted to its thread; then asked for its
// report (saved: its heading says how the net is contoured), which must not say the net is contoured -- the count stopped, that layer's contours turned off -- and a
// count left to finish must say it is. The window opens on the desktop, so all.mjs runs this only with --gui
// (STARSTEREO_GUI=1).
//   node tools/starstereo/test/countcancel.mjs [planes]       (Windows; node build.mjs first)
import fs from 'node:fs';
import net from 'node:net';
import path from 'node:path';
import { spawn, execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
if (process.platform !== 'win32') { console.log('skip: STAR93 runs on Windows'); process.exit(0); }
if (!process.env.STARSTEREO_GUI) { console.log('skipped (opens a window: all.mjs --gui, or STARSTEREO_GUI=1)'); process.exit(0); }
const exe = path.join(root, 'build', 'win', 'STAR93.EXE');
if (!fs.existsSync(exe)) { console.log('no build/win/STAR93.EXE: node build.mjs first'); process.exit(1); }
const work = path.join(root, 'build', 'countcancel');
fs.mkdirSync(work, { recursive: true });
const N = Number(process.argv[2] || 3000000);           // (enough to count for seconds on a fast PC)
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
let fails = 0;
const check = (what, ok, out) => { console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) { fails++; if (out) console.log(String(out).split('\n').map((l) => '        | ' + l).join('\n')); } };

// the data: four sets and a scatter, as the 86Box bench's
let seed = 7;
const rnd = () => ((seed = (seed * 1103515245 + 12345) >>> 0) / 4294967296);
const rows = ['dipdir,dip'];
for (let i = 0; i < N; i++) {
  const s = [[120, 65], [200, 40], [330, 75], [0, 0]][i % 4];
  rows.push(s[1] ? `${Math.round((s[0] + (rnd() - 0.5) * 30 + 360) % 360)},${Math.round(Math.min(90, Math.max(0, s[1] + (rnd() - 0.5) * 20)))}`
    : `${Math.round(rnd() * 360)},${Math.round(rnd() * 90)}`);
}
fs.writeFileSync(path.join(work, 'BIG.CSV'), rows.join('\r\n') + '\r\n');
const log = path.join(work, 'LOG.TXT');
fs.rmSync(log, { force: true });

// one window: started, attached to, asked
async function session(fn, threads) {   // (threads: STARTHREADS -- one, for the count Esc must catch: on every core it is over in a second)
  const p = spawn(exe, ['/LISTEN', 'BIG.CSV'], { cwd: work, env: { ...process.env, STARLOG: log, ...(threads ? { STARTHREADS: String(threads) } : {}) }, stdio: 'ignore' });
  const pipe = `\\\\.\\pipe\\starstereo-${p.pid}`;
  for (let t = 0; t < 120 && !fs.readdirSync('\\\\.\\pipe\\').includes(`starstereo-${p.pid}`); t++) await sleep(250);
  const s = net.connect(pipe);
  await new Promise((r, j) => { s.once('connect', r); s.once('error', j); });
  let buf = '';
  s.on('data', (d) => { buf += d.toString('utf8'); });
  const ask = async (line, ms = 120000) => {               // the reply: up to its last line, ok or error
    buf = '';
    s.write(line + '\n');
    for (let t = 0; t < ms / 50; t++) { if (/(^|\n)(ok|error[^\n]*)\r?\n$/.test(buf)) return buf; await sleep(50); }
    return buf + '(no answer)';
  };
  try { await fn(ask, p.pid); } finally { s.destroy(); try { execFileSync('taskkill', ['/PID', String(p.pid), '/F'], { stdio: 'ignore' }); } catch { /* gone */ } }
}
const esc = (pid) => execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(here, 'keypost.ps1'), '-ProcId', String(pid), '-Vk', '27'], { stdio: 'ignore' });
const snap = (pid, png) => { try { execFileSync('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(here, '86box', 'snap2.ps1'), String(pid), png], { stdio: 'ignore' }); } catch { /* */ } };

// stopped
await session(async (ask, pid) => {
  check('the data opened', /ok/.test(await ask('stats off')));
  const t0 = Date.now();
  check('contour kernel accepted', /ok/.test(await ask('contour kernel')));
  await sleep(1500);
  snap(pid, path.join(work, 'counting.png'));
  esc(pid);
  fs.rmSync(path.join(work, 'R1.TXT'), { force: true });
  await ask('report save R1.TXT', 300000);
  const r = fs.existsSync(path.join(work, 'R1.TXT')) ? fs.readFileSync(path.join(work, 'R1.TXT'), 'utf8') : '(no report)';
  const secs = (Date.now() - t0) / 1000;
  const L = fs.existsSync(log) ? fs.readFileSync(log, 'latin1') : '';
  check(`Esc stopped the count (the window answered again ${secs.toFixed(1)} s after the contours were asked for)`, /count 5</.test(L), L);
  check('the report: not contoured (that layer\'s contours turned off)', /Statistics|rows/.test(r) && !/contoured by/i.test(r), r.slice(0, 600));
  snap(pid, path.join(work, 'stopped.png'));
}, 1);
// left to finish
for (let t = 0; t < 40; t++) { try { fs.rmSync(log, { force: true }); break; } catch { await sleep(250); } }   // (the killed window lets go of it)
await session(async (ask) => {
  await ask('stats off');
  const t0 = Date.now();
  await ask('contour kernel');
  fs.rmSync(path.join(work, 'R2.TXT'), { force: true });
  await ask('report save R2.TXT', 600000);
  const r = fs.existsSync(path.join(work, 'R2.TXT')) ? fs.readFileSync(path.join(work, 'R2.TXT'), 'utf8') : '(no report)';
  check(`a count left alone finishes (${((Date.now() - t0) / 1000).toFixed(1)} s) and the report says contoured by kernel density`, /contoured by kernel/i.test(r), r.slice(0, 600));
});
console.log(fails ? `${fails} failed` : 'all passed');
process.exit(fails ? 1 : 0);
