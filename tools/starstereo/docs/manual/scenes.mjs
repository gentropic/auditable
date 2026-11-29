// How each screenshot in the book is taken: by running the real program on the manual's data (data.mjs).
//   win: STAR93.EXE on this Windows, driven by test/wincap.ps1 -- each step `name:p:ID` posts a menu command
//        (and photographs the dialog it opens), `name:k:KEYS` posts keys; a name starting with _ is not kept
//   dos: STARSTER.EXE in js-dos (shot-dos.mjs) -- keys are js-dos codes (F10 299, Left 263, Enter 257, Esc 256,
//        letters 65..90, 340 a key that does nothing), a screenshot after each; `keep` names the ones wanted
// grey: how the print copy is made (grey.py) -- 'ink' sets every coloured mark near-black over the light net;
//       'hues' gives each colour its own grey, for pictures whose colours tell things apart
const ID = { CORE: 1160, SETS: 1168, SPLIT: 1169 };
const ANALYSIS = [299, 263, 263];                        // F10, then left twice: Analysis

export const SCENES = [
  { edition: 'win', file: 'CORE.CSV', steps: [
    ['star93-oriented-core-dialog', `p:${ID.CORE}`],
    ['star93-oriented-core-planes', 'k:{ENTER}'] ] },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['star93-sets-dialog', `p:${ID.SETS}`],
    ['star93-sets-report', 'k:{ENTER}'],
    ['star93-sets-net', 'k:{ENTER}'],
    ['_split', `p:${ID.SPLIT}`],
    ['star93-sets-split', 'k:{ENTER}'] ],
    grey: { 'star93-sets-split': 'hues' } },
  { edition: 'dos', cmd: 'STARSTER CORELOG.CSV', keys: ['wait:4000', ...ANALYSIS, 67 /* C: Oriented core */, 66 /* Bottom */, 80 /* Planes */],
    keep: { 6: 'starster-core-prompt' } },
  { edition: 'dos', cmd: 'STARSTER JOINTS.CSV', keys: ['wait:4000', ...ANALYSIS, 83 /* S: Find sets */, 65 /* Auto */, 'wait:15000', 340],
    keep: { 6: 'starster-sets-report' } },
  { edition: 'dos', cmd: 'STARSTER JOINTS.CSV', keys: ['wait:4000', 299, 262, 262 /* View */, 76 /* L: Command line */,
    ...'SETS AUTO'.split('').map((c) => c === ' ' ? 32 : c.charCodeAt(0))],
    keep: { 13: 'starster-cmdline' } },
];
