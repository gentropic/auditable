# The guide's index, kept as data: for each chapter file, a heading (its exact text) and the index entries it starts.
# `python indexmap.py` writes them into the chapters -- an \index line under each heading, marked "% (index)" so a
# second run replaces rather than repeats. Entries use makeindex's forms: "main!sub", "word@\typed{word}".
import re, os

HERE = os.path.dirname(os.path.abspath(__file__))
T = lambda w: f'{w}@\\typed{{{w}}}'          # an entry set in the typewriter face, sorted by its letters

MAP = {
 'welcome': {
  'One engine, three programs': ['editions', 'StarStereo 93', 'StarStereo 3.0', 'StarStereo 1.9'],
  'What you need': ['requirements', 'Win32s', 'Windows!versions'],
  'What is new in this release': ['new in this release'],
  'Installing': ['installing', 'plain disks', T('SETUP.EXE'), T('INSTALL.BAT'), T('PACKING.LST'), 'FreeDOS', 'starting a PC from the disk'],
  'What StarStereo remembers, and where': [T('STAR93.INI'), 'portable use', 'settings'],
  'Opening documents with a double click': ['file associations'],
  'Removing StarStereo': ['removing StarStereo'],
  'The sample data': ['sample data', T('JOINTS.CSV')],
 },
 'session': {
  'Opening the joints': ['opening a file', 'road cut, the (example)'],
  'Contours': ['contours!first look'],
  'The three sets': ['sets!finding'],
  'Will the wall stand?': ['kinematic analysis!first look'],
  'Keeping the work': ['documents!saving', 'report!writing'],
 },
 'workspace': {
  'The parts of the window': ['workspace', 'window, parts of the', 'toolbar', 'status bar'],
  'Panels and tabs': ['panels', 'tabs'],
  'Moving a panel': ['panels!moving', 'docking'],
  'Floating panels': ['panels!floating'],
  'Results': ['results'],
  'Properties': ['Properties panel', 'layers!properties'],
  'The console': ['console'],
  'Bringing files in': ['drag and drop'],
  'Small screens': ['small screens'],
  'The layout, kept': ['layout, saved'],
 },
 'data': {
  'The conventions': ['conventions', 'dip direction', 'strike!right-hand rule', 'right-hand rule', 'quadrant bearings', 'trend and plunge', 'attitude!forms'],
  'What StarStereo reads': ['CSV files', 'GeoEAS', 'field logs', 'remarks in files'],
  'Spreadsheets from Brazil and Europe': ['decimal commas', 'semicolons', 'Excel'],
  "When StarStereo can't tell which columns": ['column mapping', 'Which Columns? dialog'],
  'The table': ['table'],
  'Moving and editing': ['table!editing', 'table!keys'],
  'Columns of your own': ['columns!typed', 'dates'],
  'Undo': ['undo'],
  'Saving the data': ['saving!data', 'CSV files!writing'],
  'Into a spreadsheet, and back': ['clipboard!table', 'copying!the table', 'pasting', 'Paste as a new layer'],
  'File names in any alphabet': ['Unicode file names', 'file names'],
 },
 'net': {
  'How a direction gets onto the net': ['net!how it is made', 'lower hemisphere', 'poles'],
  'Equal area or equal angle': ['equal area (Schmidt)', 'equal angle (Wulff)', 'Schmidt net', 'Wulff net', 'projection'],
  'Poles and great circles': ['great circles'],
  'Contours': ['contours', 'Kamb contours', 'modified Kamb', 'kernel density', '1\\% counting', 'sigma'],
  'Levels and bands': ['contours!levels', 'contours!filled'],
  "The net's text": ["net's text", 'legend'],
  'Layers': ['layers'],
  'Groups': ['layers!groups', 'groups'],
 },
 'choosing': {
  'On the net': ['selection!on the net', 'lasso', 'cone selection', 'band selection'],
  'By expression': ['selection!by expression', 'expressions'],
  'Select all, none, invert': ['selection!invert'],
  'What to do with a selection': ['selection!to a new layer', 'selection!setting a column', 'deleting rows'],
 },
 'geometry': {
  'The geometry calculator': ['geometry calculator', 'intersection of planes', 'apparent dip', 'true dip', 'rake', 'three-point problem', 'small circles'],
  'A fold': ['folds', 'pi diagram', 'hinge surface', 'interlimb angle', 'axial plane'],
  'Rotations': ['rotations', 'untilting', 'fold axis!levelling', 'declination', 'history of a layer'],
  'The blind zone of a hole': ['blind zone', 'drill holes!blind zone'],
 },
 'statistics': {
  'The report': ['statistics', 'orientation tensor', 'eigenvalues', 'Woodcock K', 'mean direction'],
  'Is it Fisher?': ['Fisher distribution'],
  'Kent and Bingham': ['Kent distribution', 'Bingham distribution'],
  'Cones on the net': ['cones of confidence'],
  'Weights': ['weights', 'Terzaghi weights'],
  'Finding sets': ['sets', 'EM'],
  'A layer for each set': ['sets!as layers'],
  'EM, or k-means': ['k-means'],
  'Two groups compared': ['two groups compared'],
  'Set spacing': ['spacing', 'scanlines'],
 },
 'core': {
  'What is measured on the core': ['oriented core', 'alpha, beta, gamma', 'drill holes!oriented core'],
  'Reading a core log': ['core log'],
  "The hole's direction": ['drill holes!direction', 'surveys'],
 },
 'faults': {
  'A fault dataset': ['faults'],
  'Kinematic axes': ['P and T axes', 'kinematic axes'],
  'Right dihedra': ['right dihedra'],
  'The stress from the faults': ['stress inversion'],
  "Michael's inversion": ['Michael inversion'],
  'The optimised stress': ['stress inversion!optimised'],
  'Slip and dilation tendency': ['slip tendency', 'dilation tendency'],
  'The Mohr diagram': ['Mohr diagram'],
  'Several stresses': ['stress inversion!several stresses', 'phases'],
 },
 'rock': {
  'Kinematic analysis of a slope': ['kinematic analysis', 'slopes', 'planar sliding', 'wedge sliding', 'toppling'],
  'Rose diagrams': ['rose diagrams'],
  'Histograms': ['histograms'],
  'Uncertainty': ['uncertainty'],
 },
 'reports': {
  'Results': ['results'],
  'Notes': ['notes'],
  'Writing the report': ['report', 'report!writing'],
  'A report of your own: templates': ['report!templates', 'templates (reports)', T('.GCT')],
  'Text, or Rich Text': ['RTF', 'Markdown'],
  'Your own notes as Rich Text': ['RTF!from notes'],
  'Checking a report': ['fingerprint', 'report!checking'],
 },
 'figures': {
  'Which figure': ['figures', 'figures!numbered'],
  'Figure files': ['EPS', 'PDF', 'DXF', 'HP-GL', 'WMF', 'exporting the net'],
  'Pictures': ['BMP'],
  'Copying': ['copying!the net', 'clipboard!the net'],
  'Printing': ['printing'],
 },
 'scripts': {
  'A first script': ['scripts!GCS', 'GCS', T('param'), T('with layer')],
  'Running one': ['scripts!running', T('run'), T('/RUN'), 'parameters (scripts)', 'undo!a script'],
  'The form': ['scripts!the form', 'parameters (scripts)!the form', T('label'), T('range'), T('choose'), T('group')],
  'Values': ['GCS!values', 'planes and lines (as values)'],
  'Numbers': ['GCS!numbers', 'decimal arithmetic'],
  'Lists, records and tables': ['GCS!lists', 'GCS!tables', T('rows()')],
  'Statements': ['GCS!statements', T('sub'), T('function')],
  'Commands in a script': ['GCS!commands', 'twins (functions)', T('sets()'), T('kinematic()')],
  'When something is wrong': ['GCS!errors', 'errors in scripts'],
  'What a script can reach': ['GCS!the box', 'box, a script\'s'],
  'The same everywhere': ['GCS!the same everywhere', 'random numbers', T('seed')],
  'The console as a calculator': ['console!calculator', T('?')],
 },
 'dos': {
  'What it needs': ['StarStereo 3.0!requirements'],
  'Starting it': ['StarStereo 3.0!switches', 'switches'],
  'The screen': ['StarStereo 3.0!screen', '320 by 240 preview'],
  'The keys': ['StarStereo 3.0!keys', 'function keys'],
  'The menus': ['StarStereo 3.0!menus'],
  "The net's cursor": ['cursor on the net'],
  'The command line': ['command line'],
  'Running unattended': ['batch runs', T('/BATCH')],
  'STAR30.CFG': [T('STAR30.CFG')],
  'What is different from Windows': ['StarStereo 3.0!and Windows'],
 },
 'field': {
  'What it needs': ['StarStereo 1.9!requirements', 'CGA', 'Hercules', 'EGA', 'PC-98', 'text screen'],
  'Starting it': ['StarStereo 1.9!switches'],
  'The command line': ['StarStereo 1.9!commands'],
  'Printing': ['printing!dot-matrix', 'Epson printers'],
  'The cable': ['serial cable', T('com')],
  'Scripts and batch runs': ['StarStereo 1.9!scripts'],
  'Its parts': ['modules'],
  'Inside StarStereo 93': ['StarStereo 1.9!inside STAR93.EXE'],
 },
 'formats': {
  'CSV, with a header': ['CSV files!column names'],
  'Field logs': ['field logs!format'],
  'Plain lists and GeoEAS': ['plain lists', 'GeoEAS!format'],
  "Other programs' files": ['Dips, Stereonet, OpenStereo'],
  'The document (\\typed{.SSD})': ['documents!format', T('.SSD')],
  'Settings': ['settings!files'],
 },
 'commands': {
  'The command language': ['GCS', 'command language'],
  'The commands': ['commands!list'],
  'Scripts, and the night shift': ['scripts', T('gcs 1')],
  'Another program at the keyboard: /PIPE': [T('/PIPE'), 'automation'],
  'The window you have open': [T('/LISTEN'), 'Let other programs drive this window', 'automation!a window you have open'],
  "GCS's functions": ['GCS!functions', T('help functions')],
  'The keys': ['keys'],
 },
 'methods': {
  'The arithmetic': ['integer arithmetic', 'fixed point'],
  'References': ['references'],
 },
 'messages': {'Opening and reading': ['messages']},
 'trouble': {'Starting': ['troubleshooting']},
}

MARK = '% (index)'
for f, heads in MAP.items():
    p = os.path.join(HERE, 'chapters', f + '.tex')
    lines = open(p, encoding='utf-8').read().split('\n')
    lines = [l for l in lines if not l.endswith(MARK)]
    out, done = [], set()
    for l in lines:
        out.append(l)
        m = re.match(r'\\(?:sub)?section\{(.*?)\}(\\label\{[^}]*\})?\s*$', l)
        if m and m.group(1) in heads and m.group(1) not in done:
            done.add(m.group(1))
            out.append(''.join(f'\\index{{{k}}}' for k in heads[m.group(1)]) + MARK)
    missing = set(heads) - done
    if missing: raise SystemExit(f'{f}: no heading {missing}')
    open(p, 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
print('index entries written')
