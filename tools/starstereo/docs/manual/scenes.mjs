// How each screenshot in the book is taken: by running the real program on the manual's data (data.mjs).
//   win: STAR93.EXE on this Windows, driven by test/wincap.ps1 -- each step `name:p:ID` posts a menu command
//        (and photographs the dialog it opens), `name:k:KEYS` posts keys; a name starting with _ is not kept
//   dos: STAR30.EXE in js-dos (shot-dos.mjs) -- keys are js-dos codes (F10 299, Left 263, Enter 257, Esc 256,
//        letters 65..90, 340 a key that does nothing), a screenshot after each; `keep` names the ones wanted
// grey: how the print copy is made (grey.py) -- 'ink' sets every coloured mark near-black over the light net;
//       'hues' gives each colour its own grey, for pictures whose colours tell things apart
const ID = { CORE: 1160, FOLD: 1161, REPORT: 1052, SETS: 1168, SPLIT: 1169, COMPARE: 1170, SPACING: 1171, BINGHAM: 1173,
  FAULTS: 1174, DIHEDRA: 1175, PTAXES: 1177, STRESS: 1178, TEND: 1185, MOHR: 1186, STRESSOPT: 1187, PHASES: 1188,
  KIN: 1189, ROSE: 1190, HIST: 1191, UNC: 1192, NET: 1025, ACCOUNT: 1195, TABLE: 1090, KAMB: 1041,
  CONSOLE: 1199, PROPS: 1201, FLOAT: 1202, LPROPWIN: 1085, LAYOUT: 1060 };
// (the workspace, stage 5: an account opens in a tab -- nothing to close; the net brought forward with Window > The
//  net; the slope, rose, histogram and uncertainty are forms in the Properties panel, part of the window -- a plain
//  command, Enter is Compute; a drawn result's account is "Show the account", the latest made)
const ANALYSIS = [299, 263, 263];                        // F10, then left twice: Analysis

export const SCENES = [
  // chapter 2: a first session -- one sitting with the road cut, each picture the state the steps before left
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['star93-session-open', '0'],
    ['star93-session-table', String(ID.TABLE)], ['_net', String(ID.NET)],
    ['star93-session-kamb', String(ID.KAMB)],
    ['_sets', `p:${ID.SETS}`], ['_run', 'k:{ENTER}'], ['_x', 'k:{ESC}'], ['_net2', String(ID.NET)], ['star93-session-sets', '0'],
    ['_kin', String(ID.KIN)], ['_k', 'k:135/60{ENTER}'], ['_w', '0'], ['star93-session-slope', '0'],
    ['_rep', `p:${ID.REPORT}`], ['star93-session-report', '0'] ],
    grey: { 'star93-session-sets': 'hues', 'star93-session-slope': 'hues' } },
  // chapter 13: figures -- a rose made, then the console's figure list
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_rose', String(ID.ROSE)], ['_ok', 'k:{ENTER}'], ['_con', String(ID.CONSOLE)], ['_t', 'k:figures{ENTER}'], ['star93-fig-list', '0'] ] },
  // chapter 7: geometry and rotations -- the calculator; the fold read, then levelled; a hole's blind zone
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_g', 'p:1163'], ['_k', 'k:{DOWN}{DOWN}{TAB}135/35{TAB}260/70{ENTER}'], ['star93-geom-calc', '0'] ] },
  { edition: 'win', file: 'FOLD.CSV', steps: [
    ['star93-geom-fold', 'p:1161'], ['_ok', 'k:{ENTER}'], ['star93-geom-foldnet', '0'],
    ['star93-geom-rotate', 'p:1164'], ['_lv', 'k:{DOWN}'], ['star93-geom-level', '0'], ['_run', 'k:{ENTER}'], ['_x', 'k:{ESC}'],
    ['star93-geom-levelled', '0'] ], grey: { 'star93-geom-foldnet': 'hues', 'star93-geom-levelled': 'hues' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['star93-geom-blindform', 'p:1162'], ['_run', 'k:{ENTER}'], ['_x', 'k:{ESC}'], ['star93-geom-blind', '0'] ],
    grey: { 'star93-geom-blind': 'hues' } },
  // chapter 6: choosing rows -- a lasso round the north-west set, the selection made a layer; an expression on the scanline
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['star93-choose-lasso', 'm:105/120;215/105;250/190;205/260;120/250;95/180;105/120'],
    ['star93-choose-layer', '1114'] ], grey: { 'star93-choose-lasso': 'hues', 'star93-choose-layer': 'hues' } },
  { edition: 'win', file: 'SCAN.CSV', steps: [
    ['_e', 'p:1113'], ['_t', 'k:set = 2 and distance < 15'], ['star93-choose-exprdlg', '0'],
    ['_ok', 'k:{ENTER}'], ['star93-choose-exprtable', String(ID.TABLE)] ] },
  // chapter 5: the net -- the four contourings of the road cut, the Wulff net, great circles on the fold, three layers
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['star93-net-kamb', String(ID.KAMB)], ['star93-net-modified', '1044'], ['star93-net-kernel', '1045'], ['star93-net-filled', '1047'],
    ['_f', '1047'], ['_k', '1045'], ['star93-net-wulff', '1031'] ],
    grey: { 'star93-net-kamb': 'hues', 'star93-net-modified': 'hues', 'star93-net-kernel': 'hues', 'star93-net-filled': 'hues', 'star93-net-wulff': 'hues' } },
  { edition: 'win', file: 'FOLD.CSV', steps: [['star93-net-circles', '1021']] },
  { edition: 'win', file: 'JOINTS.CSV', argline: 'JOINTS.CSV FOLD.CSV', steps: [['star93-net-layers', '0']], grey: { 'star93-net-layers': 'hues' } },
  // chapter 4: your data -- a Brazilian field sheet whose headers StarStereo can't place (the mapping dialog), and a
  // table with columns of its own
  { edition: 'win', file: 'CAMPO.CSV', steps: [['star93-data-map', '0'], ['_ok', 'k:{ENTER}'], ['star93-data-campo', String(ID.TABLE)]] },
  { edition: 'win', file: 'SCAN.CSV', steps: [['star93-data-table', String(ID.TABLE)]] },
  // chapter 3: the workspace -- its parts (an account, Properties, the console open), a panel floated, the console at
  // work, a layer's own properties window, and the window at 640 x 480
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_sets', `p:${ID.SETS}`], ['_run', 'k:{ENTER}'], ['_x', 'k:{ESC}'], ['_props', String(ID.PROPS)], ['_con', String(ID.CONSOLE)],
    ['_net', String(ID.NET)], ['star93-workspace-parts', '0'],
    ['_con2', String(ID.CONSOLE)], ['_fl', String(ID.FLOAT)], ['star93-workspace-float', '0'] ],
    grey: { 'star93-workspace-parts': 'hues', 'star93-workspace-float': 'hues' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_con', String(ID.CONSOLE)], ['_t', 'k:sets auto{ENTER}'], ['_w', '0'], ['_t2', 'k:kinematic 135/60{ENTER}'], ['_w2', '0'],
    ['_t3', 'k:results{ENTER}'], ['star93-workspace-console', '0'] ],
    grey: { 'star93-workspace-console': 'hues' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [['star93-workspace-lprops', String(ID.LPROPWIN)]] },
  { edition: 'win', file: 'JOINTS.CSV', width: 640, height: 480, steps: [['star93-workspace-vga', String(ID.KAMB)]] },
  // chapter 1: the three editions with the road cut and its Kamb contours
  { edition: 'win', file: 'JOINTS.CSV', steps: [['star93-welcome', '1041']] },
  { edition: 'dos', cmd: 'STAR30 JOINTS.CSV /KAMB /NOLOGO', keys: ['wait:6000'], keep: { 0: 'star30-welcome' } },
  // chapter 14: a script's parameters as a form -- STAR30 (Down twice: the focus on a ranged one, its hint on the status
  // line; Enter runs it, its output in a box) and STAR93 (the dialog; Enter, the console with what it printed)
  { edition: 'dos', cmd: 'STAR30 JOINTS.CSV /RUN SLOPE.GCS /NOLOGO', scripts: ['SLOPE.GCS'], keys: ['wait:6000', 264, 264, 257, 'wait:12000', 265],
    keep: { 2: 'star30-script-form', 4: 'star30-script-out' } },
  { edition: 'win', file: 'JOINTS.CSV', argline: 'JOINTS.CSV /RUN SLOPE.GCS', scripts: ['SLOPE.GCS'], steps: [
    ['star93-script-form', '0'], ['_run', 'k:{ENTER}'], ['star93-script-console', '0'] ] },
  // the site's: a script that makes its own data (three sets at three kappas, each a layer), then the view turned from
  // the console -- the contours and the world's grid turn with it
  { edition: 'win', file: 'JOINTS.CSV', argline: '/RUN KAPPA.GCS n=150', scripts: ['KAPPA.GCS'], steps: [
    ['_w', '0'], ['_look', 'k:look 40->300{ENTER}'], ['star93-console-turned', '0'] ] },
  { edition: 'field', machine: 'cga', aspect: '4:3', cmd: 'STAR19 JOINTS.CSV /KAMB', keys: ['wait:8000'], keep: { 0: 'star19-welcome' } },
  { edition: 'win', file: 'CORE.CSV', steps: [
    ['star93-oriented-core-panel', `p:${ID.CORE}`],              // (a tool: its panel; Enter runs it, Escape closes it)
    ['_run', 'k:{ENTER}'], ['_x', 'k:{ESC}'],
    ['star93-oriented-core-planes', '0'] ] },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['star93-sets-panel', `p:${ID.SETS}`],
    ['_run', 'k:{ENTER}'], ['_x', 'k:{ESC}'],
    ['star93-sets-report', '0'],
    ['star93-sets-net', String(ID.NET)],
    ['_split', `p:${ID.SPLIT}`], ['_run2', 'k:{ENTER}'], ['_x2', 'k:{ESC}'],
    ['star93-sets-split', '0'] ],
    grey: { 'star93-sets-split': 'hues' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_report', `p:${ID.REPORT}`],
    ['star93-report', '0'] ] },                                   // (photographed again: the first can catch it unpainted)
  { edition: 'win', file: 'JOINTS.CSV', steps: [                  // (a picture between keys: each a moment's pause)
    ['_sets', `p:${ID.SETS}`], ['_rep', 'k:{ENTER}'], ['_x', 'k:{ESC}'], ['_w1', '0'], ['_net', String(ID.NET)], ['_w2', '0'],
    ['_compare', `p:${ID.COMPARE}`], ['_ok', 'k:{ENTER}'], ['_x2', 'k:{ESC}'], ['_w3', '0'],
    ['star93-compare', '0'] ] },
  { edition: 'win', file: 'FOLD.CSV', steps: [
    ['_fold', `p:${ID.FOLD}`], ['_net', String(ID.NET)],
    ['star93-fold-cones', String(ID.BINGHAM)] ] },
  { edition: 'win', file: 'SCAN.CSV', steps: [
    ['_spacing', `p:${ID.SPACING}`], ['_ok', 'k:{ENTER}'], ['_x', 'k:{ESC}'],
    ['star93-spacing', '0'] ] },
  { edition: 'win', file: 'FAULTS.CSV', steps: [
    ['star93-faults-net', '0'],
    ['star93-faults-pt', String(ID.PTAXES)],
    ['_faults', `p:${ID.FAULTS}`], ['star93-faults-report', '0'] ] },
  { edition: 'win', file: 'FAULTS.CSV', steps: [
    ['star93-dihedra', String(ID.DIHEDRA)] ],
    grey: { 'star93-dihedra': 'hues' } },
  { edition: 'win', file: 'FAULTS.CSV', steps: [
    ['_stress', `p:${ID.STRESS}`], ['star93-stress-report', '0'], ['_net', String(ID.NET)], ['_w', '0'],
    ['star93-tend-panel', `p:${ID.TEND}`], ['_tend', 'k:60{TAB}20{TAB}10{TAB}{DOWN}{ENTER}'], ['_x', 'k:{ESC}'], ['star93-tend-report', '0'], ['_net2', String(ID.NET)], ['star93-tend-net', '0'],
    ['star93-mohr', String(ID.MOHR)] ],
    grey: { 'star93-tend-net': 'hues', 'star93-mohr': 'hues' } },
  { edition: 'win', file: 'TWOPHASE.CSV', steps: [
    ['_phases', `p:${ID.PHASES}`], ['star93-phases', '0'], ['_net', String(ID.NET)], ['star93-phases-net', '0'] ] },
  { edition: 'dos', cmd: 'STAR30 FAULTS.CSV', keys: ['wait:4000', ...ANALYSIS, 73 /* I: Stress inversion */, 'wait:8000', 340],
    keep: { 5: 'star30-stress-report' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [               // chapter 11: the slope (face 135/60, phi 30, lateral 20)
    ['star93-kin-form', String(ID.KIN)], ['_k', 'k:135/60{ENTER}'], ['star93-kin-planar', '0'],
    ['star93-kin-report', String(ID.ACCOUNT)] ],
    grey: { 'star93-kin-planar': 'hues' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_kin', String(ID.KIN)], ['_k', 'k:135/60{TAB}{TAB}{TAB}{TAB}{RIGHT}{ENTER}'], ['star93-kin-wedge', '0'] ],
    grey: { 'star93-kin-wedge': 'hues' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_kin', String(ID.KIN)], ['_k', 'k:135/60{TAB}{TAB}{TAB}{TAB}{RIGHT}{RIGHT}{ENTER}'], ['star93-kin-topple', '0'] ],
    grey: { 'star93-kin-topple': 'hues' } },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['star93-rose-form', String(ID.ROSE)], ['_ok', 'k:{ENTER}'], ['star93-rose', '0'], ['star93-rose-report', String(ID.ACCOUNT)],
    ['_h', String(ID.HIST)], ['_ok2', 'k:{ENTER}'], ['star93-hist', '0'] ] },
  { edition: 'win', file: 'JOINTS.CSV', steps: [
    ['_kin', String(ID.KIN)], ['_k', 'k:135/60{TAB}{TAB}{TAB}{TAB}{LEFT}{ENTER}'],   // (drawn: None -- only the clouds)
    ['star93-unc-form', String(ID.UNC)], ['_u', 'k:{TAB}{TAB}{TAB}{RIGHT}{ENTER}'], ['_w', '0'], ['star93-unc-net', '0'],
    ['star93-unc-report', String(ID.ACCOUNT)] ],
    grey: { 'star93-unc-net': 'hues' } },
  { edition: 'dos', cmd: 'STAR30 JOINTS.CSV', keys: ['wait:4000', 299, 262, 262 /* View */, 76 /* L: Command line */,
    ...'KINEMATIC 135/60 WEDGE'.split('').map((c) => c === ' ' ? 32 : c.charCodeAt(0)), 257, 'wait:8000'],
    keep: { 27: 'star30-kin-report' } },
  { edition: 'dos', cmd: 'STAR30 CORELOG.CSV', keys: ['wait:4000', ...ANALYSIS, 67 /* C: Oriented core */, 66 /* Bottom */, 80 /* Planes */],
    keep: { 6: 'star30-core-prompt' } },
  { edition: 'dos', cmd: 'STAR30 JOINTS.CSV', keys: ['wait:4000', ...ANALYSIS, 83 /* S: Find sets */, 65 /* Auto */, 'wait:15000', 340],
    keep: { 6: 'star30-sets-report' } },
  { edition: 'dos', cmd: 'STAR30 JOINTS.CSV', keys: ['wait:4000', 299, 262, 262 /* View */, 76 /* L: Command line */,
    ...'SETS AUTO'.split('').map((c) => c === ' ' ? 32 : c.charCodeAt(0))],
    keep: { 13: 'star30-cmdline' } },
  // chapter 15: the Field Edition -- on a Hercules portable, on the text screen, its help (a module), and its printout
  { edition: 'field', machine: 'hercules', aspect: '4:3', cmd: 'STAR19 JOINTS.CSV /KAMB', keys: ['wait:9000', 256], keep: { 1: 'star19-herc' } },
  { edition: 'field', aspect: '4:3', cmd: 'STAR19 JOINTS.CSV /KAMB /TEXT', keys: ['wait:9000', 256], keep: { 1: 'star19-text' } },
  { edition: 'field', cmd: 'STAR19 JOINTS.CSV', keys: ['wait:6000', 72, 69, 76, 80, 257], keep: { 5: 'star19-help' } },
  { edition: 'prn', cmd: 'STAR19 JOINTS.CSV /KAMB /PRINT NET.PRN /BATCH', keep: { 'NET.PRN': 'star19-printout' } },
  // chapter 14: the DOS edition -- its keys (F1), a menu (F10, along to Plot), the net's cursor, the table; the preview
  { edition: 'dos', cmd: 'STAR30 JOINTS.CSV /KAMB /NOLOGO', keys: ['wait:4000', 290 /* F1 */, 256, 299 /* F10 */, 262, 262, 262 /* Plot */,
    256, 256, 264 /* the cursor */, 264, 262, 258 /* Tab: the table */],
    keep: { 1: 'star30-keys', 6: 'star30-menu', 11: 'star30-cursor', 12: 'star30-table' } },
  { edition: 'dos', cmd: 'STAR30 JOINTS.CSV /KAMB /NOLOGO /X', keys: ['wait:4000'], keep: { 0: 'star30-preview' } },
];

// The texts: files a program writes, set in the book as they come (a report, a script's answers). Made by running the
// native STAR30 (the same engine, built with clang as the tests build it) on the manual's data, with the date fixed
// (STARSTEREO_DATE) so the sample doesn't change by the day. Long lines are folded at FOLD columns, as a page must.
export const FOLD = 76;
export const TEXTS = [
  // chapter 13: the program's own PDFs -- the net (kernel density, filled) and a rose, as figure files
  { name: 'export-pdfs', file: 'JOINTS.CSV', keep: { 'NET.PDF': 'export-net.pdf', 'ROSE.PDF': 'export-rose.pdf' }, script: [
    'contour kernel', 'contour filled on', 'pdf NET.PDF', 'rose strike', 'pdf ROSE.PDF figure 2'] },
  // chapter 14: GCS scripts (docs/manual/scripts, printed in the book as they are) and what they printed
  { name: 'gcs-sets', file: 'JOINTS.CSV', scriptFile: 'SETS.GCS', stdout: true },
  { name: 'gcs-slope', file: 'JOINTS.CSV', scriptFile: 'SLOPE.GCS', stdout: true },
  { name: 'gcs-slope2', file: 'JOINTS.CSV', scriptFile: 'SLOPE.GCS', args: ['face=215/75', 'limits=30', 'by=20'], stdout: true },
  { name: 'gcs-faces', file: 'JOINTS.CSV', scriptFile: 'FACES.GCS', stdout: true },
  // chapter 12: a report of one's own, made by a template (scripts/SITE.GCT, printed in the book as it is)
  { name: 'report-site', file: 'JOINTS.CSV', date: '2007-03-14 10:20', out: 'SITE.TXT', files: ['SITE.GCT'], script: [
    'sets auto', 'kinematic 220/70 30 20', 'report save SITE.TXT template SITE.GCT'] },
  { name: 'report-slope', file: 'JOINTS.CSV', date: '2007-03-14 10:20', out: 'REPORT.TXT', script: [
    'gcs 1',
    'kinematic 135/60',
    'rose strike',
    'result 1 notes The road cut at km 12, east wall: the face as designed, before blasting.',
    'report save REPORT.TXT'] },
];
