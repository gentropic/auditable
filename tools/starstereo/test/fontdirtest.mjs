#!/usr/bin/env node
// core/fontdir.c: StarStereo 3.0's fonts for the figure files, found as files. With WINDIR set to this Windows (its
// FONTS folder: Arial, Microsoft YaHei, Segoe UI Emoji ...), each face is found and opened, and has its letters; and a
// font beside the program comes before Windows' (Segoe UI's file put there as ARIAL.TTF is the Arial taken). Windows
// only: its fonts are the test's.
//   node tools/starstereo/test/fontdirtest.mjs
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.join(here, '..');
if (process.platform !== 'win32') { console.log('skip: the test reads Windows\' fonts'); process.exit(0); }
const work = path.join(root, 'build', 'fontdirtest');
fs.rmSync(work, { recursive: true, force: true });
fs.mkdirSync(path.join(work, 'own', 'FONTS'), { recursive: true });
const exe = path.join(work, 'fontdirtest.exe'), core = path.join(root, 'core');
execFileSync('clang', ['-std=c89', '-pedantic', '-Werror=declaration-after-statement', '-O2', '-Wall', '-Wno-deprecated-declarations', '-I' + core, '-o', exe,
  path.join(here, 'fontdirtest.c'), path.join(core, 'fontdir.c'), path.join(core, 'ttf.c'), path.join(core, 'fileio.c')], { stdio: 'inherit' });

let fails = 0, n = 0;
const check = (what, ok, detail) => { n++; console.log(`${ok ? 'ok  ' : 'FAIL'}  ${what}`); if (!ok) { fails++; if (detail !== undefined) console.log(String(detail).split('\n').map((l) => '        | ' + l).join('\n')); } };
const run = (windir, exePath) => execFileSync(exe, [exePath], { env: { ...process.env, WINDIR: windir, windir }, encoding: 'utf8' });
const face = (out, name) => out.split('\n').find((l) => l.includes(' ' + name + ' '));
const has = (line, cp) => line && new RegExp(` ${cp}:1\\b`).test(line);

const win = process.env.WINDIR || 'C:\\Windows', fonts = path.join(win, 'Fonts');
const own = path.join(work, 'own', 'STAR30.EXE');
let out = run(win, own);
const arial = face(out, 'Arial'), yahei = face(out, 'MicrosoftYaHei'), emoji = face(out, 'SegoeUIEmoji');
check('WINDIR\'s FONTS: Arial found, with A and Ł', has(arial, '41') && has(arial, '141'), out);
if (fs.existsSync(path.join(fonts, 'msyh.ttc'))) check('... Microsoft YaHei, from its .TTC, with 节', has(yahei, '8282'), out);
if (fs.existsSync(path.join(fonts, 'seguiemj.ttf'))) check('... Segoe UI Emoji, with 🌋 (past the BMP)', has(emoji, '1F30B'), out);
check('every face either found or missing (the run goes on: ten lines)', out.trim().split('\n').length === 10, out);
if (fs.existsSync(path.join(fonts, 'segoeui.ttf'))) {
  fs.copyFileSync(path.join(fonts, 'segoeui.ttf'), path.join(work, 'own', 'FONTS', 'ARIAL.TTF'));
  out = run(win, own);
  const mine = face(out, 'Arial');
  check('a font in FONTS beside the program comes first: the ARIAL.TTF there (Segoe UI\'s 5395 glyphs), not Windows\'', mine && / glyphs 5395 /.test(mine), out);
}

console.log(`\n${fails ? `${fails} FAILED of ${n}` : `all ${n} passed`}`);
process.exit(fails ? 1 : 0);
