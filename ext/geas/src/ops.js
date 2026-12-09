// op (proto) — the op descriptor model, harvested into geas FIRST (op-over-geas: the
// substrate's first real consumer). Lives here until a 2nd consumer proves the shape →
// then extract @gcu/op. Design: spec_inbox/gcu-works-substrate-specs/op-effect-and-frontends-NOTE.md.
//
// Effect-class = orthogonal FACETS (the schema behaviour derives from) + named PRESETS (the
// one-word declared API). Nothing here persists yet, so the vocabulary stays revisable.

// ── the facet vocabulary (freeze-grade once a ledger persists it; not yet) ──
export const WRITES = ['none', 'view', 'doc', 'fs', 'net'];   // what the op mutates (net incl. devices)
export const REVERSE = ['recompute', 'snapshot', 'inverse', 'none'];   // how it undoes

// named presets → facet tuples (declare a preset; the TUPLE is what behaviour reads)
export const EFFECT_PRESETS = {
  pure:        { writes: 'none', reverse: 'recompute', pure: true },
  read:        { writes: 'none', reverse: 'recompute', pure: false },
  view:        { writes: 'view', reverse: 'snapshot',  pure: false },
  edit:        { writes: 'doc',  reverse: 'snapshot',  pure: false },
  write:       { writes: 'fs',   reverse: 'snapshot',  pure: false },
  egress:      { writes: 'net',  reverse: 'none',      pure: false },
  destructive: { writes: 'doc',  reverse: 'none',      pure: false },
};

// resolve a declared effect (a preset name OR an explicit partial tuple) → the full tuple
export function effectFacets(effect) {
  if (typeof effect === 'string') {
    const f = EFFECT_PRESETS[effect];
    if (!f) throw new Error(`op: unknown effect preset "${effect}"`);
    return f;
  }
  return { writes: 'none', reverse: 'recompute', pure: false, ...effect };   // explicit edge-case tuple
}

// ── behaviour derivations: each reads the ONE facet it cares about (not a switch on preset) ──
export function gateOf(facets) {                     // agent / confirm gate
  const base = facets.writes === 'net' ? 'always'
    : (facets.writes === 'doc' || facets.writes === 'fs') ? 'confirm'
      : 'free';                                      // none / view
  return (facets.reverse === 'none' && base === 'confirm') ? 'double' : base;   // irreversible → escalate
}
export const undoOf = (facets) => facets.reverse;                                   // recompute|snapshot|inverse|none
export const cacheable = (facets) => facets.pure && facets.writes === 'none';       // flowsheet may cache + stale-on-input
export const dirtiesDoc = (facets) => facets.writes === 'doc';
export const ledgered = (facets) => facets.writes === 'doc' || facets.writes === 'fs' || facets.writes === 'net';

// ── coherence validator: rejects the nonsense tuples facets can over-generate ──
export function validateEffect(effect) {
  const f = effectFacets(effect);
  if (!WRITES.includes(f.writes)) return `bad writes "${f.writes}"`;
  if (!REVERSE.includes(f.reverse)) return `bad reverse "${f.reverse}"`;
  if (f.pure && f.writes !== 'none') return `pure op cannot write (writes:${f.writes})`;
  if (f.writes === 'none' && f.reverse !== 'recompute') return `non-writing op must be reverse:recompute`;
  if (f.writes === 'net' && f.reverse === 'recompute') return `network op cannot be reverse:recompute`;
  return null;
}

// ── the geas builtins, classified by effect — coreutils are the textbook effect cases, so this
// table is the facet taxonomy's acceptance test. Each descriptor is the SINGLE source the doc
// projection renders: `summary` = the NAME line; optional `synopsis` (string | string[]),
// `doc` (DESCRIPTION prose, \n\n-separated paragraphs ok), `examples` (string[]), `seeAlso`
// (related command names). Synopses reflect the flags geas ACTUALLY parses, not the full
// GNU surface — they're honest about this implementation. ──
export const GEAS_OPS = {
  // pure — output is a function of args/stdin, no side effect
  echo: {
    effect: 'pure', summary: 'write arguments to stdout',
    synopsis: 'echo [-neE] [arg ...]',
    doc: 'Write each argument to stdout, separated by single spaces and followed by a newline. `-n` suppresses the trailing newline; `-e` enables backslash escape interpretation (\\n, \\t, …); `-E` disables it (the default). Flags combine, e.g. -ne.',
    examples: ['echo hello world', 'echo -n "no trailing newline"', 'echo -e "col1\\tcol2"'],
    seeAlso: ['printf'],
  },
  printf: {
    effect: 'pure', summary: 'format and print data',
    synopsis: 'printf format [arg ...]',
    doc: 'Format and print ARGs under the control of FORMAT — literal text, backslash escapes, and % conversion specs (%s string, %d integer, %x hex, %f float, …). The format is reused until all arguments are consumed.',
    examples: ['printf "%s = %d\\n" count 42', 'printf "%05.2f\\n" 3.14159'],
    seeAlso: ['echo'],
  },
  seq: {
    effect: 'pure', summary: 'print a sequence of numbers',
    synopsis: 'seq [-s sep] [first [incr]] last',
    doc: 'Print numbers from FIRST (default 1) to LAST, stepping by INCR (default 1), one per line. `-s` sets the separator instead of a newline.',
    examples: ['seq 5', 'seq 2 2 10', 'seq -s , 1 5'],
  },
  true: {
    effect: 'pure', summary: 'do nothing, successfully',
    doc: 'Do nothing and exit with status 0. Used as a no-op or to force a success status, e.g. in `while true` loops.',
    seeAlso: ['false', ':'],
  },
  false: {
    effect: 'pure', summary: 'do nothing, unsuccessfully',
    doc: 'Do nothing and exit with status 1 (failure). The counterpart to `true`.',
    seeAlso: ['true', ':'],
  },
  ':': {
    effect: 'pure', summary: 'the null command — expand args, return success',
    synopsis: ': [arg ...]',
    doc: 'The null command. Expands its arguments (so expansion side effects happen) and returns success without doing anything else. Common as a no-op placeholder or a `while :` infinite loop.',
    seeAlso: ['true'],
  },
  test: {
    effect: 'pure', summary: 'evaluate a conditional expression',
    synopsis: 'test expression',
    doc: 'Evaluate a conditional EXPRESSION, exiting 0 (true) or 1 (false). File tests: -e exists, -f regular file, -d directory, -s non-empty, -r/-w/-x access. String tests: -z empty, -n non-empty, = (or ==) / !=, < / > (sort order; quote them, or they\'re redirections). -v NAME: the variable is set. Numeric: -eq -ne -lt -le -gt -ge. Combine with -a (and), -o (or), ! and ( ). `[[ ]]` does the same without the quoting.',
    examples: ['test -f /etc/works.json', 'test "$count" -gt 10'],
    seeAlso: ['[', '[['],
  },
  '[': {
    effect: 'pure', summary: 'evaluate a conditional expression (test)',
    synopsis: '[ expression ]',
    doc: 'An alias for `test` that requires a closing `]` as its final argument, so conditionals read naturally as `[ -f file ]`.',
    examples: ['[ -d /tmp ] && echo present'],
    seeAlso: ['test'],
  },
  sort: {
    effect: 'pure', summary: 'sort lines of text',
    synopsis: ['sort [-bdfgiMhnRrVsuz] [-k key]... [-t sep] [-o out] [file ...]', 'sort -c|-C [options] [file]'],
    doc: 'Sort the lines of FILEs (or stdin), bytewise by default. `-n` numeric, `-g` general numeric (floats, exponents), `-h` human sizes (2K, 1G), `-V` version (v1.9 < v1.10), `-M` month names, `-R` random, `-f` ignore case, `-d` dictionary order, `-b` ignore leading blanks, `-r` reverse.\n\n`-k F[.C][opts][,F[.C][opts]]` sorts on a key (repeatable; a key with its own letters, e.g. `-k2,2n`, ignores the global ones); `-t SEP` sets the field separator (default: runs of blanks). Lines whose keys compare equal fall back to the whole line unless `-s` (stable).\n\n`-u` keeps the first of each run of equal keys, `-c` reports the first disorder (`-C` silently), `-o FILE` writes FILE after reading all input (so `sort -o f f` is safe). sort has to read everything before it prints anything.',
    examples: ['sort names.txt', 'sort -t, -k2,2n -k1,1 people.csv', 'du -h | sort -h', 'sort -u -o list.txt list.txt'],
    seeAlso: ['uniq', 'cut'],
  },
  uniq: {
    effect: 'pure', summary: 'filter adjacent repeated lines',
    synopsis: 'uniq [-cdDiu] [-f fields] [-s chars] [-w chars] [input [output]]',
    doc: 'Collapse adjacent matching lines (sort first for global uniqueness). `-c` prefix the count, `-d` only repeated lines (once), `-D` all repeated lines, `-u` only unrepeated lines, `-i` ignore case, `-f N` skip N fields, `-s N` skip N characters, `-w N` compare only N characters. An OUTPUT operand writes there instead of stdout.',
    examples: ['sort log.txt | uniq', 'sort words | uniq -c | sort -rn | head'],
    seeAlso: ['sort'],
  },
  cut: {
    effect: 'pure', summary: 'select fields/columns from each line',
    synopsis: ['cut -f list [-d delim] [-s] [--complement] [--output-delimiter=s] [file ...]', 'cut -c list [file ...]', 'cut -b list [file ...]'],
    doc: 'Select parts of each line, streaming. `-f` picks delimited fields (`-d`, default TAB; lines without one pass whole unless `-s`), `-c` characters, `-b` bytes. LIST is comma-separated: N, N-M, N-, -M. Fields come out in input order, whatever the LIST order. `--complement` keeps everything else.',
    examples: ['cut -d, -f1,3 data.csv', 'cut -c1-10 file.txt', 'cut -d: -f1 --complement /etc/passwd'],
    seeAlso: ['tr', 'grep'],
  },
  tr: {
    effect: 'pure', summary: 'translate, squeeze or delete characters',
    synopsis: 'tr [-cdst] set1 [set2]',
    doc: 'Translate characters of stdin from SET1 to SET2 (SET2 is padded with its last character). Sets take ranges (a-z), classes ([:alpha:] [:digit:] [:space:] [:upper:] [:lower:] [:punct:] …), escapes (\\n \\t \\NNN) and repeats ([x*] fills, [x*3]). `-d` deletes SET1, `-s` squeezes runs, `-c` complements SET1, `-t` truncates SET1 to SET2\'s length.',
    examples: ["tr '[:lower:]' '[:upper:]'", 'tr -d "\\r"', "tr -s ' '", "tr -c '[:alnum:]\\n' _"],
    seeAlso: ['cut', 'sed'],
  },
  sed: {
    effect: 'pure', summary: 'stream editor: filter and transform text',
    synopsis: ['sed [-nEsz] [-l n] script [file ...]', 'sed [-nEsz] -e script ... [-f scriptfile ...] [file ...]', 'sed -i[suffix] [options] script file ...'],
    doc: 'Run a sed SCRIPT over each line of the input (FILEs as one stream, or stdin), a line at a time — GNU sed\'s language, checked against GNU sed 4.9.\n\nAddresses: `N`, `$`, `/re/` (`I` ignore case, `M` multi-line), `\\cREc`, `first~step`, ranges `a,b`, `a,+N`, `a,~N`, `0,/re/`, and `!` to negate. Regexes are POSIX basic (`-E` extended); an empty regex reuses the last.\n\nCommands: `s/re/repl/flags` (flags `g`, `N`, `p`, `i`, `m`, `w file`; in REPL `&`, `\\1`–`\\9`, `\\n`, `\\U` `\\L` `\\u` `\\l` `\\E`), `y/abc/xyz/`, `p` `P` `d` `D` `n` `N` `g` `G` `h` `H` `x` `z`, `a` `i` `c text` (or `a\\` + lines), `=`, `l [n]`, `q [code]` `Q [code]`, `r file` `R file` `w file` `W file`, `F`, `b` `t` `T [label]`, `:label`, `{ … }`, `#` comments.\n\nOptions: `-n` no automatic printing, `-e`/`-f` add script, `-E`/`-r` extended regexps, `-s` files are separate (line numbers and `$` per file), `-z` NUL-separated lines, `-i[SUFFIX]` edit files in place (through a temporary file; SUFFIX keeps a backup, `*` in it stands for the name), `-l N` line width for `l`. The `e` command (run a shell command) is not supported.',
    examples: ["sed 's/foo/bar/g' in.txt > out.txt", "sed -n '10,20p' big.log", "sed -i.bak '/^#/d' config", "sed -E 's/([0-9]+)-([0-9]+)/\\2-\\1/'", "sed '$!N;s/\\n/ /'", "sed -n '/start/,/end/{//!p}'"],
    seeAlso: ['grep', 'tr', 'cut'],
  },
  basename: {
    effect: 'pure', summary: 'strip the directory (and a suffix) from a name',
    synopsis: ['basename name [suffix]', 'basename -a [-s suffix] name ...'],
    doc: 'Print NAME without its leading directories and trailing slashes, and without SUFFIX if given. `-a` takes several names, `-s` a suffix for all of them, `-z` ends each with NUL.',
    examples: ['basename /data/run1/model.csv .csv', 'for f in *.txt; do mv "$f" "$(basename "$f" .txt).md"; done'],
    seeAlso: ['dirname', 'realpath'],
  },
  dirname: {
    effect: 'pure', summary: 'strip the last part of a name',
    synopsis: 'dirname [-z] name ...',
    doc: 'Print each NAME without its last component (`.` when there is no slash, `/` for the root).',
    examples: ['dirname /data/run1/model.csv', 'cd "$(dirname "$0")"'],
    seeAlso: ['basename', 'realpath'],
  },
  nl: {
    effect: 'pure', summary: 'number lines',
    synopsis: 'nl [-b a|t|n|pRE] [-n ln|rn|rz] [-w width] [-s sep] [-v start] [-i incr] [file ...]',
    doc: 'Copy FILEs (or stdin) numbering the lines: by default the non-empty ones (`-b t`), right-aligned in 6 columns and followed by a TAB. `-b a` numbers every line, `-b pRE` those matching RE; `-n ln`/`rn`/`rz` left, right or zero-padded; `-w`, `-s`, `-v`, `-i` set width, separator, first number and step.',
    examples: ['nl script.sh', 'nl -b a -w 3 -s ": " notes.txt'],
    seeAlso: ['cat'],
  },
  paste: {
    effect: 'pure', summary: 'merge lines of files side by side',
    synopsis: 'paste [-s] [-d list] [file ...]',
    doc: 'Join line N of each FILE with TABs (or the characters of LIST in turn; `\\n` `\\t` `\\\\` `\\0` work). `-` is stdin, and may appear more than once (`paste - - -` folds stdin into three columns). `-s` joins all the lines of each file instead, one file per output line.',
    examples: ['paste names.txt ages.txt', 'seq 6 | paste - - -', 'paste -sd, list.txt'],
    seeAlso: ['join', 'cut'],
  },
  join: {
    effect: 'pure', summary: 'join the lines of two sorted files on a field',
    synopsis: 'join [-i] [-t c] [-1 f] [-2 f] [-a 1|2] [-v 1|2] [-e s] [-o list|auto] [--header] file1 file2',
    doc: 'For each pair of lines with the same join field (field 1, or `-1 F` / `-2 F` / `-j F`), print the field, then the rest of the line from FILE1, then from FILE2. Both files must be sorted on that field (`sort -k`). Fields are separated by blanks, or by C with `-t C`. `-a N` also prints unpaired lines of file N, `-v N` only those; `-o 1.2,2.3,0` chooses the output fields (`auto`: as many as the first line has), with `-e S` for missing ones; `-i` ignores case; `--header` joins the first lines as headers.',
    examples: ['join -t, -1 1 -2 1 people.csv cities.csv', 'join -a1 -e NA -o 0,1.2,2.2 a b'],
    seeAlso: ['sort', 'paste', 'comm'],
  },
  comm: {
    effect: 'pure', summary: 'compare two sorted files line by line',
    synopsis: 'comm [-123] [--output-delimiter=s] [--total] file1 file2',
    doc: 'Three columns: lines only in FILE1, only in FILE2, in both (indented by TABs). `-1` `-2` `-3` hide a column, so `comm -12 a b` prints the lines common to both. Reports input that isn\'t sorted.',
    examples: ['comm -12 <(sort a) <(sort b)', 'comm -23 wanted.txt have.txt'],
    seeAlso: ['join', 'sort', 'uniq'],
  },
  tac: {
    effect: 'pure', summary: 'print lines in reverse order',
    synopsis: 'tac [-b] [-r] [-s sep] [file ...]',
    doc: 'Print each FILE last line first. `-s SEP` uses SEP as the record separator (`-r`: SEP is a regex), `-b` attaches it before the record instead of after. Reads the whole input first.',
    examples: ['tac log.txt | head', 'tac -s, <<< "a,b,c,"'],
    seeAlso: ['rev', 'sort'],
  },
  rev: {
    effect: 'pure', summary: 'reverse the characters of each line',
    synopsis: 'rev [file ...]',
    doc: 'Print each line with its characters in reverse order, streamed.',
    examples: ['echo hello | rev', 'rev names | sort | rev'],
    seeAlso: ['tac'],
  },
  fold: {
    effect: 'pure', summary: 'wrap lines to a width',
    synopsis: 'fold [-bs] [-w width] [file ...]',
    doc: 'Break lines longer than WIDTH columns (default 80; TABs count to the next multiple of 8). `-s` breaks after the last blank instead of mid-word, `-b` counts bytes.',
    examples: ['fold -w 72 -s essay.txt'],
    seeAlso: ['cut', 'expand'],
  },
  expand: {
    effect: 'pure', summary: 'convert tabs to spaces',
    synopsis: 'expand [-i] [-t n|list] [file ...]',
    doc: 'Replace TABs with spaces to the next tab stop (every 8 columns, `-t N` every N, `-t 4,10,20` at those columns). `-i` only leading TABs.',
    examples: ['expand -t 4 code.c'],
    seeAlso: ['unexpand', 'fold'],
  },
  unexpand: {
    effect: 'pure', summary: 'convert spaces to tabs',
    synopsis: 'unexpand [-a] [-t n] [file ...]',
    doc: 'Replace runs of leading spaces that reach a tab stop with TABs; `-a` every such run, not only leading ones (`-t N` implies `-a`).',
    examples: ['unexpand -a table.txt'],
    seeAlso: ['expand'],
  },
  split: {
    effect: 'write', summary: 'split a file into pieces',
    synopsis: ['split [-l lines | -b size | -n chunks] [-a len] [-d] [--additional-suffix=s] [file [prefix]]'],
    doc: 'Write FILE (or stdin) into PREFIXaa, PREFIXab, … (prefix `x`): 1000 lines each by default, `-l N` lines, `-b SIZE` bytes (K, M, G), or `-n N` equal pieces. `-d` numeric suffixes, `-a N` suffix length; without `-a` names widen GNU\'s way (…yz, zaaa…). Streams: a piece is written as it fills.',
    examples: ['split -l 100000 big.csv part_', 'split -b 1440K -d disk.img floppy_', 'cat part_* > whole'],
    seeAlso: ['cat', 'head'],
  },
  shuf: {
    effect: 'pure', summary: 'shuffle lines',
    synopsis: ['shuf [-n count] [-o file] [file]', 'shuf -e [-n count] arg ...', 'shuf -i lo-hi [-n count]'],
    doc: 'Print the lines of FILE (or stdin, or the ARGs with `-e`, or the numbers LO..HI with `-i`) in random order (crypto randomness). `-n N` prints only N; `-r` picks with repetition (forever, unless `-n`).',
    examples: ['shuf -n 1 quotes.txt', 'shuf -i 1-49 -n 6', 'shuf -r -n 1000 -e H T'],
    seeAlso: ['sort'],
  },
  od: {
    effect: 'read', summary: 'dump bytes in octal, hex, decimal, characters or floats',
    synopsis: 'od [-A d|o|x|n] [-t type]... [-j skip] [-N bytes] [-w width] [-v] [-abcdfilosx] [file ...]',
    doc: 'Print the bytes of FILEs (or stdin), 16 per line, after their offset. `-t` chooses each line\'s form: `a` named characters, `c` characters and escapes, `d` `o` `u` `x` integers of 1, 2, 4 or 8 bytes (`x1`, `d4`, `uC`, `xL`), `f4` `f8` floats; a `z` suffix adds the printable characters at the end. Several `-t` give several lines per offset. Shorthands: `-b` (o1) `-c` `-d` (u2) `-o` (o2) `-s` (d2) `-x` (x2) `-f` (f4). `-A` sets the offset radix (`n`: none), `-j` skips, `-N` limits, `-w` changes the width; repeated lines collapse to `*` unless `-v`. Little-endian; output matches GNU od.',
    examples: ['od -c file.txt', 'od -A x -t x1z -N 64 disk.img', 'od -t f8 grid.bin | head'],
    seeAlso: ['base64', 'cmp'],
  },
  cmp: {
    effect: 'read', summary: 'compare two files byte by byte',
    synopsis: 'cmp [-b] [-l] [-s] [-i skip[:skip2]] [-n bytes] file1 [file2]',
    doc: 'Report the first byte where FILE1 and FILE2 (default stdin) differ: `a b differ: byte N, line M`, exit 1; identical files exit 0; an error exits 2. `-l` lists every differing byte (in octal), `-b` shows the bytes, `-s` says nothing, `-i` skips, `-n` limits.',
    examples: ['cmp old.bin new.bin', 'cmp -s a b && echo same'],
    seeAlso: ['md5sum', 'od', 'comm'],
  },
  expr: {
    effect: 'pure', summary: 'evaluate an expression',
    synopsis: 'expr expression',
    doc: 'Evaluate EXPRESSION — each operator a separate word — and print the result: `+ - * / %` on integers (any size), `< <= = != >= >` (numeric when both are numbers), `|` `&`, `STRING : REGEX` (anchored BRE: the match length, or the `\\(…\\)` group), `length` `substr` `index` `match`, and parentheses. Exit 0 if the result is neither empty nor 0, 1 if it is, 2 for a bad expression.',
    examples: ['i=$(expr $i + 1)', 'expr "$file" : \'.*\\.\\(.*\\)\'', 'expr length "$s"'],
    seeAlso: ['test'],
  },
  yes: {
    effect: 'pure', summary: 'print a line over and over',
    synopsis: 'yes [string ...]',
    doc: 'Print STRING (default `y`) forever, until whatever reads it stops.',
    examples: ['yes | head -n 3', 'yes "" | head -n 100 > blank.txt'],
    seeAlso: ['seq'],
  },
  printenv: {
    effect: 'read', summary: 'print environment variables',
    synopsis: 'printenv [-0] [name ...]',
    doc: 'Print the value of each NAME (exit 1 if one is unset), or every variable as NAME=VALUE.',
    examples: ['printenv HOME', 'printenv | sort'],
    seeAlso: ['env', 'export'],
  },
  whoami: {
    effect: 'read', summary: 'print the user name',
    synopsis: 'whoami',
    doc: 'Print $USER (or $LOGNAME).',
    examples: ['whoami'],
    seeAlso: ['printenv'],
  },
  uname: {
    effect: 'read', summary: 'print system information',
    synopsis: 'uname [-asnrvmo]',
    doc: 'Print what geas runs on: `-s` geas, `-n` $HOSTNAME, `-r` the version, `-v` the browser (or node), `-m` js, `-o` GCU; `-a` all of them.',
    examples: ['uname -a'],
    seeAlso: ['nproc'],
  },
  nproc: {
    effect: 'read', summary: 'print the number of processors',
    synopsis: 'nproc [--ignore=n]',
    doc: 'Print the number of logical processors the browser reports (navigator.hardwareConcurrency), less N with `--ignore`.',
    examples: ['nproc'],
    seeAlso: ['uname'],
  },
  timeout: {
    effect: { writes: 'doc', reverse: 'none' }, summary: 'run a command with a time limit (effect = what it runs)',
    synopsis: 'timeout [--preserve-status] [-v] duration command [arg ...]',
    doc: 'Run COMMAND; if it is still running after DURATION (seconds, or with s m h d), stop it and exit 124. JavaScript can\'t kill a running function, so the command stops at its next output, read, `sleep` or loop turn; one doing none of those (pure computation) keeps running in the background, silenced. Ctrl+C reaches the command too.',
    examples: ['timeout 5 slow-thing', 'timeout 0.5s yes > /dev/null'],
    seeAlso: ['xargs'],
  },
  base64: {
    effect: 'pure', summary: 'base64 encode/decode',
    synopsis: 'base64 [-d] [-i] [-w cols] [file]',
    doc: 'Base64-encode FILE or stdin (bytes, streamed), wrapped at 76 columns (`-w 0` for none), or decode with `-d` (`-i` skips characters outside the alphabet).',
    examples: ['echo hi | base64', 'base64 -d token.b64 > token.bin', 'base64 -w0 image.png'],
    seeAlso: ['md5sum', 'sha256sum'],
  },
  md5sum: {
    effect: 'pure', summary: 'compute or check MD5 checksums',
    synopsis: ['md5sum [--tag] [file ...]', 'md5sum -c [--quiet|--status] [--strict] [list ...]'],
    doc: 'Print the MD5 of each FILE (or stdin), read a chunk at a time: `HEX  NAME`. `-c` reads such lines back and checks each file (OK / FAILED), exiting 1 if any failed. sha1sum, sha256sum and sha512sum work the same.',
    examples: ['md5sum *.zip > SUMS', 'md5sum -c SUMS'],
    seeAlso: ['sha1sum', 'sha256sum', 'sha512sum', 'cksum'],
  },
  sha1sum: {
    effect: 'pure', summary: 'compute or check SHA-1 checksums',
    synopsis: ['sha1sum [--tag] [file ...]', 'sha1sum -c [list ...]'],
    doc: 'As md5sum, with SHA-1.',
    examples: ['sha1sum release.tar'],
    seeAlso: ['md5sum', 'sha256sum'],
  },
  sha256sum: {
    effect: 'pure', summary: 'compute or check SHA-256 checksums',
    synopsis: ['sha256sum [--tag] [file ...]', 'sha256sum -c [list ...]'],
    doc: 'As md5sum, with SHA-256.',
    examples: ['sha256sum dist.zip', 'sha256sum -c SHA256SUMS'],
    seeAlso: ['md5sum', 'sha512sum'],
  },
  sha512sum: {
    effect: 'pure', summary: 'compute or check SHA-512 checksums',
    synopsis: ['sha512sum [--tag] [file ...]', 'sha512sum -c [list ...]'],
    doc: 'As md5sum, with SHA-512.',
    examples: ['sha512sum image.iso'],
    seeAlso: ['sha256sum'],
  },
  cksum: {
    effect: 'pure', summary: 'POSIX CRC checksum and byte count',
    synopsis: 'cksum [file ...]',
    doc: 'Print the POSIX CRC-32 and the size in bytes of each FILE (or stdin): `CRC SIZE NAME`, the same numbers as any POSIX system.',
    examples: ['cksum floppy.img'],
    seeAlso: ['md5sum'],
  },
  // read — reads the fs / session state, no mutation
  pwd: {
    effect: 'read', summary: 'print the working directory',
    synopsis: 'pwd',
    doc: 'Print the absolute pathname of the current working directory.',
    seeAlso: ['cd'],
  },
  cat: {
    effect: 'read', summary: 'concatenate files to stdout',
    synopsis: 'cat [-AbeEnstTv] [file ...]',
    doc: 'Copy FILEs (`-` = stdin) to stdout in order, bytes as they are, a chunk at a time. With no files, copies stdin. `-n` numbers lines, `-b` numbers non-blank lines, `-s` squeezes runs of blank lines, `-E` marks line ends with $, `-T` shows tabs as ^I, `-v` shows control characters, `-A` = -vET.',
    examples: ['cat README.md', 'cat part1 part2 > whole.bin', 'cat -n script.sh'],
    seeAlso: ['head', 'tail', 'tee'],
  },
  ls: {
    effect: 'read', summary: 'list directory contents',
    synopsis: 'ls [-la] [path ...]',
    doc: 'List the contents of each PATH (default: the current directory), sorted by name. `-l` long format (type flag, size, name); `-a` include dotfiles. Flags combine, e.g. -la.',
    examples: ['ls', 'ls -la /home/nb', 'ls /projects'],
    seeAlso: ['tree', 'stat', 'find'],
  },
  tree: {
    effect: 'read', summary: 'list contents as an indented tree',
    synopsis: 'tree [-L level] [path]',
    doc: 'List PATH (default cwd) recursively as an indented tree. `-L` (alias --level) limits how deep the descent goes.',
    examples: ['tree', 'tree -L 2 /projects'],
    seeAlso: ['ls', 'find'],
  },
  stat: {
    effect: 'read', summary: 'display file status',
    synopsis: 'stat [-c format] [file ...]',
    doc: 'Display status (type, size, metadata) for each FILE. `-c` selects a custom format string, e.g. %n name, %s size.',
    examples: ['stat notebook.txt', "stat -c '%s' big.bin"],
    seeAlso: ['ls'],
  },
  realpath: {
    effect: 'read', summary: 'print the resolved absolute path',
    synopsis: 'realpath [-e|-m] [-s] [-q] [--relative-to=dir] file ...',
    doc: 'Print each FILE as an absolute path with `.`, `..` and symlinks resolved. All but the last component must exist (`-e`: all of it, `-m`: none). `-s` leaves symlinks alone; `--relative-to=DIR` prints the path relative to DIR.',
    examples: ['realpath ../data', 'realpath --relative-to=/projects /projects/a/b.txt'],
    seeAlso: ['readlink', 'basename', 'dirname'],
  },
  readlink: {
    effect: 'read', summary: 'print where a symbolic link points',
    synopsis: 'readlink [-f|-e|-m] [-n] [-v] file ...',
    doc: 'Print the target of each symbolic link (exit 1, silently, for anything else; `-v` says why). `-f`, `-e`, `-m` resolve the whole path like realpath.',
    examples: ['readlink current', 'readlink -f ./link/file'],
    seeAlso: ['realpath'],
  },
  mktemp: {
    effect: 'write', summary: 'create a uniquely named temporary file or directory',
    synopsis: 'mktemp [-d] [-u] [-q] [-p dir] [-t] [--suffix=s] [template]',
    doc: 'Create a new empty file (`-d`: directory) named after TEMPLATE, its trailing X\'s (at least 3) replaced by random letters and digits, and print its name. With no template: $TMPDIR/tmp.XXXXXXXXXX (or /tmp). A template is relative to the current directory unless `-p DIR` or `-t`. `-u` only prints a name.',
    examples: ['f=$(mktemp)', 'dir=$(mktemp -d -p /scratch run.XXXX)', 'mktemp out.XXXXXX.csv'],
    seeAlso: ['touch', 'mkdir'],
  },
  truncate: {
    effect: 'write', summary: 'set the size of a file',
    synopsis: 'truncate -s [+-<>/%]size [-c] [-r ref] file ...',
    doc: 'Make each FILE SIZE bytes long (K, M, G suffixes): shorter cuts it, longer pads with zero bytes; a missing file is created (not with `-c`). `+N` grows by N, `-N` shrinks by N, `<N` at most, `>N` at least, `/N` and `%N` round down and up to a multiple. `-r REF` uses REF\'s size.',
    examples: ['truncate -s 0 app.log', 'truncate -s 1440K floppy.img'],
    seeAlso: ['split', 'stat'],
  },
  rmdir: {
    effect: { writes: 'fs', reverse: 'snapshot' }, summary: 'remove empty directories',
    synopsis: 'rmdir [-p] [-v] [--ignore-fail-on-non-empty] dir ...',
    doc: 'Remove each DIR, which must be empty. `-p` then removes its now-empty parents too (`rmdir -p a/b/c`).',
    examples: ['rmdir build', 'rmdir -p out/2026/12'],
    seeAlso: ['rm', 'mkdir'],
  },
  unlink: {
    effect: { writes: 'fs', reverse: 'none' }, summary: 'remove one file',
    synopsis: 'unlink file',
    doc: 'Remove FILE — exactly one, never a directory, no options.',
    examples: ['unlink stale.lock'],
    seeAlso: ['rm'],
  },
  find: {
    effect: 'read', summary: 'search for files',
    synopsis: 'find [path] [expression]',
    doc: 'Recursively search PATH for entries matching an EXPRESSION. Tests: -name / -iname (glob), -path, -type f|d, -size, -empty, -maxdepth / -mindepth. Actions: -print (default), -print0 (NUL-separated, pairs with `xargs -0`). Combine with -a (and) / -o (or).',
    examples: ["find . -name '*.txt'", 'find /projects -type d', "find . -name '*.tmp' -print0 | xargs -0 rm"],
    seeAlso: ['ls', 'grep', 'xargs'],
  },
  head: {
    effect: 'read', summary: 'output the first part of files',
    synopsis: ['head [-n [-]count] [-qv] [file ...]', 'head -c [-]bytes [file ...]'],
    doc: 'Output the first COUNT lines (default 10) of each FILE or stdin, then stop reading — on a pipe, the producer stops too. `-n -N` prints all but the last N lines; `-c N` counts bytes instead (K, M, G suffixes; `-c -N` all but the last N bytes). `-N` is short for `-n N`. With several files each gets a `==> name <==` header (`-q` none, `-v` always).',
    examples: ['head -n 5 log.txt', 'ls | head', 'head -c 512 disk.img > boot.bin'],
    seeAlso: ['tail', 'cat'],
  },
  tail: {
    effect: 'read', summary: 'output the last part of files',
    synopsis: ['tail [-n [+]count] [-qv] [file ...]', 'tail -c [+]bytes [file ...]'],
    doc: 'Output the last COUNT lines (default 10) of each FILE or stdin. On a file that can seek, tail reads only its end, however big the file. `-n +K` starts at line K instead (`tail -n +2` skips a header); `-c` counts bytes. `-N` / `+N` are short for `-n N` / `-n +N`.',
    examples: ['tail -n 20 log.txt', 'tail -n +2 data.csv', 'tail -c 4 file.bin'],
    seeAlso: ['head', 'cat'],
  },
  wc: {
    effect: 'read', summary: 'count lines, words, characters and bytes',
    synopsis: 'wc [-clmwL] [file ...]',
    doc: 'Count FILEs or stdin, streamed. With no flag, prints lines, words and bytes; `-l` lines, `-w` words, `-c` bytes, `-m` characters (UTF-8), `-L` the longest line. Several files add a total line.',
    examples: ['wc -l file.txt', 'ls | wc -l', 'wc -c *.bin'],
    seeAlso: ['grep'],
  },
  grep: {
    effect: 'read', summary: 'search text for a pattern',
    synopsis: ['grep [options] pattern [file ...]', 'grep [options] -e pattern ... [-f file] [file ...]'],
    doc: 'Print the lines of FILEs (or stdin) matching PATTERN, a POSIX basic regular expression (`\\(` groups, `\\|`, `\\{m,n\\}`, `[[:alpha:]]` classes, `\\<` `\\>` word edges, `\\1` backreferences).\n\nSyntax: `-E` extended regexps (also `egrep`), `-F` fixed strings (`fgrep`), `-P` JavaScript regexps. Patterns: `-e PAT` (repeatable), `-f FILE` (one per line). Matching: `-i` ignore case, `-v` invert, `-w` whole words, `-x` whole lines.\n\nOutput: `-n` line numbers, `-H`/`-h` with/without file names, `-o` only the matching parts, `-c` a count per file, `-l`/`-L` only names of files with/without a match, `-q` nothing (exit status only, stops at the first match), `-m N` stop after N matches, `-A N` / `-B N` / `-C N` (or `-N`) lines of context, separated by `--`. `-s` hides file errors.\n\nFiles: `-r` searches directories (`--include=GLOB`, `--exclude=GLOB`, `--exclude-dir=GLOB`); a file with NUL bytes is binary — a match is reported, not printed (`-a` treats it as text, `-I` skips it).\n\nExit status: 0 a line matched, 1 none, 2 an error (but `-q` with a match is 0).',
    examples: ['grep -i error log.txt', "ls | grep '\\.js$'", "grep -rn --include='*.js' TODO src", "grep -E '^(GET|POST) ' access.log", 'grep -c "" file', 'grep -B2 -A2 panic dmesg.txt'],
    seeAlso: ['find', 'cut', 'wc'],
  },
  du: {
    effect: 'read', summary: 'estimate file space usage',
    synopsis: 'du [-hs] [-d depth] [path ...]',
    doc: 'Estimate disk usage of each PATH, summed recursively. `-h` human-readable sizes, `-s` print only the grand total, `-d` limit the reported subtree depth.',
    examples: ['du -sh /projects', 'du -d1 /home'],
    seeAlso: ['df', 'ls'],
  },
  df: {
    effect: 'read', summary: 'report filesystem space usage',
    synopsis: 'df [-h]',
    doc: 'Report space usage of the mounted VFS filesystems. `-h` for human-readable sizes.',
    examples: ['df -h'],
    seeAlso: ['du'],
  },
  which: {
    effect: 'read', summary: 'locate a command',
    synopsis: 'which name ...',
    doc: 'Report, for each NAME, whether it resolves to a builtin, a shell function, or is not found.',
    examples: ['which ls grep frobnicate'],
    seeAlso: ['command', 'op'],
  },
  date: {
    effect: 'read', summary: 'print the date and time',
    synopsis: 'date [+format]',
    doc: 'Print the current date and time. A leading `+FORMAT` controls the output with strftime-style specifiers (%Y %m %d %H %M %S %a %b %e %T).',
    examples: ['date', "date +%Y-%m-%d"],
  },
  env: {
    effect: 'read', summary: 'print the environment',
    synopsis: 'env',
    doc: 'Print the shell environment, one NAME=value pair per line.',
    examples: ['env', 'env | grep PATH'],
    seeAlso: ['export', 'set'],
  },
  read: {
    effect: 'read', summary: 'read a line of input into variables',
    synopsis: 'read [-rs] [-p prompt] [-n n] [-d delim] [-t sec] name ...',
    doc: 'Read one line of input and split it across the NAMEs by $IFS. `-r` raw (no backslash escapes), `-p` print PROMPT first, `-s` silent (no echo), `-n N` stop after N characters, `-d` end at DELIM instead of newline, `-t` time out after SEC seconds. To split a string you already have, feed it with a here-string (`<<<`), not a pipe: a pipeline stage is a subshell, so `echo "$s" | read a b` sets nothing in this shell.',
    examples: ['read -p "Name: " name', 'read -r line', 'read y m d <<< "2026 12 08"'],
    seeAlso: ['echo'],
  },
  // view — mutates session/shell state (cwd, vars, screen), reversible, not the fs/a doc
  cd: {
    effect: 'view', summary: 'change the working directory',
    synopsis: 'cd [dir]',
    doc: 'Change the working directory to DIR (default $HOME) and update $PWD. Reversible within the session — it touches shell state, not the filesystem.',
    examples: ['cd /projects', 'cd ..', 'cd'],
    seeAlso: ['pwd'],
  },
  clear: {
    effect: 'view', summary: 'clear the terminal screen',
    synopsis: 'clear',
    doc: 'Clear the terminal screen and move the cursor to the top-left.',
  },
  set: {
    effect: 'view', summary: 'set shell options / positional params',
    synopsis: 'set [-o option] [+o option] [arg ...]',
    doc: 'Set or unset shell options and positional parameters. `-o name` enables an option (errexit, nounset, xtrace, …), `+o name` disables it. Bare ARGs replace the positional parameters $1, $2, ….',
    examples: ['set -o errexit', 'set -- a b c'],
    seeAlso: ['export', 'shift'],
  },
  export: {
    effect: 'view', summary: 'mark variables for the environment',
    synopsis: 'export [-p] [name[=value] ...]',
    doc: 'Mark variables for export to the environment of subsequently run commands. With `=value`, assign first. With no names, or -p, list the variables as commands that would recreate them. geas doesn\'t keep exported and plain shell variables apart: every variable is in the environment.',
    examples: ['export PATH=/bin:/usr/bin', 'export DEBUG=1'],
    seeAlso: ['env', 'set', 'local'],
  },
  local: {
    effect: 'view', summary: 'declare a function-local variable',
    synopsis: 'local name[=value] ...',
    doc: 'Declare variables local to the current shell function; they are unset when the function returns. Valid only inside a function.',
    examples: ['local count=0'],
    seeAlso: ['export', 'set'],
  },
  shift: {
    effect: 'view', summary: 'shift positional parameters',
    synopsis: 'shift [n]',
    doc: 'Shift the positional parameters left by N (default 1): $2 becomes $1, and so on. Used to consume arguments in a loop.',
    examples: ['shift', 'shift 2'],
    seeAlso: ['set'],
  },
  // write — reversible fs mutation
  mkdir: {
    effect: 'write', summary: 'make directories',
    synopsis: 'mkdir [-p] dir ...',
    doc: 'Create each DIRectory. `-p` creates missing parent directories and does not error if the target already exists.',
    examples: ['mkdir build', 'mkdir -p a/b/c'],
    seeAlso: ['rm', 'touch'],
  },
  touch: {
    effect: 'write', summary: 'create files / update timestamps',
    synopsis: 'touch file ...',
    doc: 'Create each FILE empty if it does not exist, or update its modification time if it does.',
    examples: ['touch notes.txt'],
    seeAlso: ['mkdir', 'cat'],
  },
  cp: {
    effect: 'write', summary: 'copy files',
    synopsis: 'cp [-r] source ... dest',
    doc: 'Copy SOURCE to DEST (or into DEST when DEST is a directory). `-r` copies directories recursively. The copy is reversible by removing the new file.',
    examples: ['cp a.txt b.txt', 'cp -r src/ backup/'],
    seeAlso: ['mv', 'rm'],
  },
  mv: {
    effect: 'write', summary: 'move or rename files',
    synopsis: 'mv source ... dest',
    doc: 'Rename SOURCE to DEST, or move one or more SOURCEs into a DEST directory.',
    examples: ['mv old.txt new.txt', 'mv *.png images/'],
    seeAlso: ['cp', 'rm'],
  },
  tee: {
    effect: 'write', summary: 'copy stdin to stdout and to files',
    synopsis: 'tee [-a] file ...',
    doc: 'Copy stdin to stdout AND to each FILE, a chunk at a time, bytes as they are. `-a` appends instead of overwriting. If stdout goes away (`| head`), tee keeps writing the files.',
    examples: ['ls | tee listing.txt', 'make 2>&1 | tee -a build.log'],
    seeAlso: ['cat'],
  },
  // destructive — irreversible loss (fs, not a doc → the explicit tuple, not the doc `destructive` preset)
  rm: {
    effect: { writes: 'fs', reverse: 'none' }, summary: 'remove files and directories',
    synopsis: 'rm [-rf] file ...',
    doc: 'Remove each FILE. `-r` recurses into directories, `-f` ignores missing files and never prompts.\n\nIrreversible — there is no trash. Because the descriptor declares writes:fs + reverse:none, an agent is gated to a double-confirm before this runs.',
    examples: ['rm tmp.txt', 'rm -rf build/'],
    seeAlso: ['mv', 'mkdir'],
  },
  // meta — effect is the UNION of whatever they run (dynamic); conservative default, noted
  eval: {
    effect: { writes: 'doc', reverse: 'none' }, summary: 'run arguments as a command (effect = what it runs)',
    synopsis: 'eval [arg ...]',
    doc: 'Concatenate ARGs into one command and execute it in the current shell. The real effect is whatever that command does; the descriptor\'s classification is a conservative upper bound, since the target is only known at runtime.',
    examples: ['eval "$cmd"'],
    seeAlso: ['source', 'command', 'xargs'],
  },
  source: {
    effect: { writes: 'doc', reverse: 'none' }, summary: 'execute a script in the current shell (effect = the script)',
    synopsis: 'source file [arg ...]',
    doc: 'Read and execute commands from FILE in the CURRENT shell, so its variable and function definitions persist. Effect = the script\'s effect.',
    examples: ['source ~/.geasrc'],
    seeAlso: ['.', 'eval'],
  },
  '.': {
    effect: { writes: 'doc', reverse: 'none' }, summary: 'execute a script in the current shell (source)',
    synopsis: '. file [arg ...]',
    doc: 'Synonym for `source`: execute FILE in the current shell.',
    examples: ['. ./env.sh'],
    seeAlso: ['source'],
  },
  command: {
    effect: 'read', summary: 'run a command, bypassing functions',
    synopsis: 'command [-v | -V] name [arg ...]',
    doc: 'Run NAME as a builtin or external command, bypassing any shell function or alias of the same name. -v prints how NAME would be found (an alias as the command that defines it, anything else by its name), -V says what it is; status 1 if it isn\'t found.',
    examples: ['command ls'],
    seeAlso: ['which', 'eval'],
  },
  xargs: {
    effect: { writes: 'doc', reverse: 'none' }, summary: 'build and run commands from stdin (effect = what it runs)',
    synopsis: 'xargs [-0rt] [-a file] [-d delim] [-E eof] [-I repl] [-L lines] [-n max] [command [arg ...]]',
    doc: 'Run COMMAND (default echo) with arguments read from stdin, as they arrive. Arguments are separated by blanks; "…" and \'…\' quote and \\ escapes. `-0` reads NUL-separated input (pairs with `find -print0`), `-d C` splits on C only. `-n N` passes at most N arguments per run, `-L N` the arguments of N lines, `-I R` runs once per line with R replaced by it. `-t` prints each command first; `-a FILE` reads FILE instead of stdin. Nothing runs when the input is empty. Exit 123 if a run failed, 127 if the command wasn\'t found.',
    examples: ["find . -name '*.tmp' -print0 | xargs -0 rm", 'cat urls | xargs -n1 echo', "ls *.csv | xargs -I{} cp {} backup/{}"],
    seeAlso: ['find', 'eval'],
  },
  break: {
    effect: 'pure', summary: 'leave a loop',
    synopsis: 'break [n]',
    doc: 'Leave the innermost `for`, `while` or `until` loop — or the Nth enclosing one.',
    examples: ['while read line; do [ "$line" = END ] && break; echo "$line"; done < f'],
    seeAlso: ['continue'],
  },
  continue: {
    effect: 'pure', summary: 'go round a loop again',
    synopsis: 'continue [n]',
    doc: 'Skip the rest of this pass of the innermost loop (or of the Nth enclosing one) and start the next.',
    examples: ['for f in *; do [ -d "$f" ] && continue; wc -l "$f"; done'],
    seeAlso: ['break'],
  },
  getopts: {
    effect: 'read', summary: 'parse positional parameters as options',
    synopsis: 'getopts optstring name [arg ...]',
    doc: 'Parse positional parameters as options per OPTSTRING, one option per call, for a `while getopts` loop. Sets NAME to the option letter and $OPTARG / $OPTIND.',
    examples: ['while getopts "vf:" opt; do echo "$opt"; done'],
    seeAlso: ['set', 'shift'],
  },
  exit: {
    effect: 'view', summary: 'exit the shell',
    synopsis: 'exit [n]',
    doc: 'Exit the shell with status N (default: the status of the last command run).',
    examples: ['exit', 'exit 1'],
    seeAlso: ['return'],
  },
  trap: {
    effect: 'read', summary: 'run commands when a signal arrives or the shell exits',
    synopsis: 'trap [action sig ...]   ·   trap - sig ...   ·   trap -p [sig ...]   ·   trap -l',
    doc: 'Set ACTION for each SIG: HUP INT QUIT TERM (by name, SIGname or number), EXIT (0) — when the shell exits, or a subshell, $(…) or job ends — or ERR — after a command fails where `set -e` would apply. When a signal ends a command and its trap is set, the trap runs (with $? the status the signal gave, 128 + its number) and the command line goes on with the next command, as in bash; `exit` in the action exits. An empty ACTION ignores the signal (`trap "" INT`: Ctrl+C does nothing). `trap - SIG` (or `trap SIG`) restores the default, which ends the command line. With no arguments, or -p, print the traps as commands that would set them. A subshell, pipeline stage, $(…) or job starts with only the signals its parent ignores. KILL can\'t be trapped; DEBUG and RETURN aren\'t supported.',
    examples: ["trap 'rm -f \"$tmp\"' EXIT", "trap 'echo interrupted; exit 1' INT TERM", "trap '' INT", "trap 'echo \"failed: $?\"' ERR", 'trap -p'],
    seeAlso: ['kill', 'exit', 'set'],
  },
  // ── names: variables, aliases, what a word is (builtins-vars.js) ──
  unset: {
    effect: 'view', summary: 'remove variables or functions',
    synopsis: 'unset [-v] [-f] name ...',
    doc: 'Remove each NAME: a variable, or — when no variable has that name — a function. -v removes only variables, -f only functions. A readonly variable can\'t be unset (status 1). Unsetting a name that doesn\'t exist is not an error.',
    examples: ['unset tmp', 'unset -f greet', 'unset -v a b c'],
    seeAlso: ['readonly', 'local', 'export'],
  },
  readonly: {
    effect: 'view', summary: 'make variables unchangeable',
    synopsis: 'readonly [-p] [name[=value] ...]',
    doc: 'Mark each NAME readonly, assigning VALUE first when given. After that, every way of changing it fails with "NAME: readonly variable" and status 1: `NAME=x`, `NAME=x cmd` (cmd doesn\'t run), read, for, getopts, ${NAME:=x}, $((NAME=1)), local, unset. Subshells, $(…) and jobs keep the mark. A readonly `local` goes away when its function returns. With no names, or -p, print the readonly variables as commands that would recreate them.',
    examples: ['readonly VERSION=1.2', 'readonly PATH', 'readonly -p'],
    seeAlso: ['unset', 'export', 'local'],
  },
  alias: {
    effect: 'view', summary: 'define or show command aliases',
    synopsis: 'alias [-p] [name[=value] ...]',
    doc: 'Define NAME as shorthand for VALUE: when NAME is the first word of a command, unquoted, it is replaced by VALUE before the line runs. An alias may use another (and may name the command it shadows: `alias ls=\'ls -F\'`); if VALUE ends in a space, the word after it is checked for an alias too. Aliases are expanded as a line is read, so one defined on a line takes effect from the next line. `\\name` or `command name` skips the alias. With no arguments, or -p, list the aliases; with NAME alone, show that one.',
    examples: ["alias ll='ls -l'", "alias sudo='sudo '", 'alias', 'alias ll', '\\ls'],
    seeAlso: ['unalias', 'type', 'command'],
  },
  unalias: {
    effect: 'view', summary: 'remove aliases',
    synopsis: 'unalias [-a] name ...',
    doc: 'Remove each alias NAME (status 1 for one that doesn\'t exist). -a removes them all.',
    examples: ['unalias ll', 'unalias -a'],
    seeAlso: ['alias'],
  },
  type: {
    effect: 'read', summary: 'say what a command name is',
    synopsis: 'type [-t] [-a] [-f] [-p] name ...',
    doc: 'Say how the shell would run each NAME, looking in the order it does: alias, keyword, function, builtin. A function is shown as it was written. -t prints one word (alias, keyword, function, builtin, or nothing for an unknown name); -a lists every match, not just the first; -f skips functions; -p and -P print paths of files to run, of which geas has none. Status 1 when any NAME isn\'t found.',
    examples: ['type ll', 'type -t if', 'type -a echo', 'type greet'],
    seeAlso: ['command', 'alias', 'which'],
  },
  '[[': {
    effect: 'pure', summary: 'test a condition (the shell keyword)',
    synopsis: '[[ expression ]]',
    doc: 'Evaluate EXPRESSION, status 0 (true) or 1 (false), 2 for a malformed one. Unlike `[`, words aren\'t split or globbed, so `[[ $x == y ]]` needs no quotes. Combine with && || ! and ( ). Strings: -z -n, `==` and `!=` (the right side is a glob pattern, quoted parts literal: `[[ $f == *.txt ]]`), `=~` (an extended regex, quoted parts literal; geas has no arrays, so the match goes in BASH_REMATCH and its groups in BASH_REMATCH_1, BASH_REMATCH_2, …), `<` `>` (sort order). Numbers: -eq -ne -lt -le -gt -ge, each side an arithmetic expression. Files: -e -a -f -d -s -r -w -x. -v NAME: the variable is set.',
    examples: ['[[ -f $f && $f == *.csv ]]', '[[ $v =~ ^([a-z]+)([0-9]+)$ ]] && echo $BASH_REMATCH_2', '[[ $n -gt 2*$m ]]', '[[ -v HOME ]]'],
    seeAlso: ['test', '['],
  },
  // ── background jobs and signals (jobs.js) ──
  jobs: {
    effect: 'read', summary: 'list the shell\'s background jobs',
    synopsis: 'jobs [-l] [-p] [-r] [jobspec ...]',
    doc: 'List the jobs started with `cmd &`: number, state (Running, Done, Exit N, Terminated…) and command. `+` marks the current job, `-` the previous. `-l` adds pids, `-p` prints only pids, `-r` only running jobs. A finished job is listed once. A job is a task inside the shell, not a separate process: it runs in a copy of the shell\'s state, as a subshell does, with no stdin; Ctrl+C doesn\'t reach it, `kill` does.',
    examples: ['sleep 60 &', 'jobs -l', 'kill %1'],
    seeAlso: ['wait', 'fg', 'kill', 'ps'],
  },
  wait: {
    effect: 'read', summary: 'wait for background jobs to finish',
    synopsis: 'wait [-n] [pid | jobspec ...]',
    doc: 'Wait for the named jobs (by pid, or %N, %%, %-, %name, %?text) and exit with the last one\'s status; with none, wait for every job and exit 0. `-n` waits for the next job to finish. A pid that isn\'t a job of this shell is an error (127). Ctrl+C stops the waiting, not the jobs.',
    examples: ['build-a & build-b & wait', 'slow & pid=$!; wait $pid; echo $?', 'wait -n'],
    seeAlso: ['jobs', 'kill'],
  },
  fg: {
    effect: 'read', summary: 'bring a background job to the foreground',
    synopsis: 'fg [jobspec]',
    doc: 'Print the job\'s command and wait for it in the foreground, so Ctrl+C reaches it; exit with its status. Default: the current job (%+).',
    examples: ['sleep 30 &', 'fg %1'],
    seeAlso: ['bg', 'jobs', 'wait'],
  },
  bg: {
    effect: 'read', summary: 'resume a stopped job in the background',
    synopsis: 'bg [jobspec]',
    doc: 'geas can\'t stop jobs (there is no Ctrl+Z), so every job is already running in the background; bg says so.',
    examples: ['bg %1'],
    seeAlso: ['fg', 'jobs'],
  },
  kill: {
    effect: 'destructive', summary: 'send a signal to a job or process',
    synopsis: 'kill [-s sig | -sig | -n num | -num] pid | jobspec ...   ·   kill -l [sig | status]',
    doc: 'Send SIG (default TERM) to each job (%N, or its pid) — it stops at its next output, read, sleep or loop turn, with status 128 + the signal\'s number (HUP 129, INT 130, QUIT 131, KILL 137, TERM 143). KILL can\'t do more than TERM: a job stuck in pure computation can only be stopped by killing the worker the shell runs in (Ctrl+C twice, or Ctrl+\\, in a terminal). `kill $$` ends the shell\'s foreground command line. Signal 0 only checks the target exists. With a host process table (ps -e), other pids are reached too. `-l` lists the signals; `-l 143` names one. STOP and CONT aren\'t supported.',
    examples: ['kill %1', 'kill -INT $!', 'kill -9 10003', 'kill -l', 'kill -0 $pid && echo alive'],
    seeAlso: ['jobs', 'pkill', 'killall', 'ps', 'wait'],
  },
  ps: {
    effect: 'read', summary: 'list the shell, its jobs and processes',
    synopsis: 'ps [-e | -A | aux] [-f]',
    doc: 'List the shell ($$) and its running background jobs: PID, STAT (S sleeping, R running), ELAPSED (wall time, not CPU time) and CMD (the command\'s name; `-f` the whole command line). `-e`, `-A` or `aux` also list the host\'s process table, when the host provides one. Jobs have pids from 10001 up.',
    examples: ['ps', 'ps -ef'],
    seeAlso: ['jobs', 'pgrep', 'kill'],
  },
  pgrep: {
    effect: 'read', summary: 'find jobs and processes by name',
    synopsis: 'pgrep [-f] [-x] [-i] [-l | -a] [-c] [-d delim] pattern',
    doc: 'Print the pids of the jobs (and host processes) whose name matches the extended regular expression PATTERN; exit 1 if none. `-f` matches the whole command line, `-x` the whole name, `-i` ignores case; `-l` prints names too, `-a` whole command lines, `-c` only a count. The shell itself never matches.',
    examples: ['pgrep sleep', 'pgrep -af "curl .*api"', 'pgrep -c .'],
    seeAlso: ['pkill', 'ps'],
  },
  pkill: {
    effect: 'destructive', summary: 'signal jobs and processes by name',
    synopsis: 'pkill [-sig | -s sig] [-f] [-x] [-i] [-c] pattern',
    doc: 'Send SIG (default TERM) to every job (and host process) whose name matches PATTERN, as pgrep finds them; exit 1 if none matched. `-c` prints how many were signalled. The shell itself is never signalled.',
    examples: ['pkill sleep', 'pkill -INT -f "make all"'],
    seeAlso: ['pgrep', 'kill', 'killall'],
  },
  killall: {
    effect: 'destructive', summary: 'signal jobs and processes by exact name',
    synopsis: 'killall [-sig | -s sig] name ...',
    doc: 'Send SIG (default TERM) to every job (and host process) whose name is exactly NAME. "NAME: no process found" (status 1) when there is none.',
    examples: ['killall sleep', 'killall -INT watch'],
    seeAlso: ['pkill', 'kill'],
  },
  return: {
    effect: 'view', summary: 'return from a shell function',
    synopsis: 'return [n]',
    doc: 'Return from the current shell function with status N (default: the last command\'s status). Valid only inside a function.',
    examples: ['return 0'],
    seeAlso: ['exit'],
  },
  // ── typed pipes: tables between commands (builtins-typed.js) ──
  'from-csv': {
    effect: 'read', summary: 'read a CSV as a typed table',
    synopsis: 'from-csv [--raw] [-d delim] [file]',
    doc: 'Read a CSV from FILE (or stdin) and pass it down the pipe as a table rather than text. Each column is typed: a column whose every cell reads as a number holds numbers (a blank is null); an integer with a leading zero ("0012") is an ID and stays text. --raw keeps every column text. -d sets the delimiter (`-d tab` for TSV). A command that does not know tables reads the same CSV text, so `from-csv f | head` still works.',
    examples: ['from-csv blocks.csv | describe', 'from-csv -d tab assays.tsv | to-json'],
    seeAlso: ['to-csv', 'from-json', 'where', 'display'],
  },
  'to-csv': {
    effect: 'pure', summary: 'write a typed table as CSV text',
    synopsis: 'to-csv',
    doc: 'Turn the table in the pipe back into CSV text. Text input passes through unchanged.',
    examples: ['from-csv b.csv | where \'fe > 50\' | to-csv > rich.csv'],
    seeAlso: ['from-csv', 'to-json'],
  },
  'from-json': {
    effect: 'read', summary: 'read JSON as a typed value',
    synopsis: 'from-json [file]',
    doc: 'Read JSON from FILE (or stdin). An array of flat objects becomes a table (columns in first-seen order, typed like from-csv); another array or an object passes as a typed value; a scalar is printed as text.',
    examples: ['from-json samples.json | sort-by au:desc | first 10'],
    seeAlso: ['to-json', 'from-csv'],
  },
  'to-json': {
    effect: 'pure', summary: 'write a typed value as JSON',
    synopsis: 'to-json [--pretty]',
    doc: 'Serialize the value in the pipe as JSON. A table becomes an array of objects keyed by column name, with numbers as numbers. --pretty (-p) indents.',
    examples: ['from-csv b.csv | to-json --pretty'],
    seeAlso: ['from-json', 'to-csv'],
  },
  where: {
    effect: 'pure', summary: 'keep the rows where an expression is true',
    synopsis: "where 'expr'",
    doc: 'Keep the rows of the table for which EXPR is true; a blank result counts as false. EXPR is @gcu/expr, the language lamina and micro filter with: comparisons (== != < <= > >=), and/or/not, `between a and b`, `in (...)`, `contains`, `matches`, arithmetic, functions such as isblank() and round(). Column names are case-insensitive; text values need quotes (rock == "ore"). An unknown column is an error.',
    examples: [`where 'fe > 50 and rock == "ore"'`, "where 'au between 1 and 5'", `where 'rock in ("ox", "tr")'`, "where 'not isblank(fe)'"],
    seeAlso: ['calc', 'select', 'group-by'],
  },
  select: {
    effect: 'pure', summary: 'keep some columns of a table',
    synopsis: 'select column...',
    doc: 'Project the table onto the named columns, in the order given. An unknown column is warned about and skipped.',
    examples: ['select hole from to au'],
    seeAlso: ['where', 'calc'],
  },
  calc: {
    effect: 'pure', summary: 'add computed columns to a table',
    synopsis: "calc 'name = expr' ...",
    doc: 'Add a column NAME computed from EXPR (@gcu/expr) on every row; a NAME that already exists is replaced. Several calcs in one stage can be listed in any order and read each other: they run in the order their dependencies need. A calc that will not parse, or reads an unknown column, is an error.',
    examples: ["calc 'ton = vol * sg'", "calc 'metal = ton * fe / 100' 'ton = vol * sg'", "calc 'fe = fe / 100'"],
    seeAlso: ['where', 'agg'],
  },
  'sort-by': {
    effect: 'pure', summary: 'sort the rows of a table',
    synopsis: 'sort-by column[:asc|:desc]... [-r]',
    doc: 'Sort the rows by one or more columns, stably. Numbers sort as numbers. A key may end in :desc or :asc; -r reverses every key. Blanks go last whichever way.',
    examples: ['sort-by au:desc', 'sort-by rock fe -r'],
    seeAlso: ['group-by', 'first'],
  },
  'group-by': {
    effect: 'pure', summary: 'group the rows of a table',
    synopsis: 'group-by column...',
    doc: 'Mark the table as grouped by the key columns and bring each group\'s rows together (groups in order of first appearance). agg then reduces each group to one row, and first/last take N rows per group; where, calc and sort-by keep the grouping.',
    examples: ["group-by rock | agg n=count 'fe=mean(fe)'", 'sort-by au -r | group-by hole | first 1'],
    seeAlso: ['agg', 'first'],
  },
  agg: {
    effect: 'pure', summary: 'reduce a table, or each group, to one row',
    synopsis: "agg '[name=]fn(expr)' ...",
    doc: 'Reduce each group (see group-by), or the whole table, to one row: the key columns and one column per spec. Functions: count (rows; count(expr) counts non-blank values), sum, mean, min, max, median, std, var (sample), first, last, nunique, and wmean(expr, weight), the weighted mean over rows where both are set. The argument is any @gcu/expr expression. Without a name the column is called fn_column (mean_fe), or count.',
    examples: ["agg count 'mean(fe)'", "group-by rock | agg 'ton=sum(vol * sg)' 'fe=wmean(fe, vol * sg)'"],
    seeAlso: ['group-by', 'describe', 'calc'],
  },
  describe: {
    effect: 'pure', summary: 'summary statistics of a table',
    synopsis: 'describe',
    doc: 'Summarize the number columns: count (non-blank), mean, std (sample), min, 25%, 50%, 75% and max (quartiles interpolated linearly), one column per input column. A table with no number columns gets count, unique, top and freq per column instead.',
    examples: ['from-csv b.csv | describe', 'from-csv b.csv | select fe au | describe'],
    seeAlso: ['agg', 'display'],
  },
  first: {
    effect: 'pure', summary: 'the first rows of a table',
    synopsis: 'first [n]',
    doc: 'Keep the first N rows (default 5); per group when the table is grouped.',
    examples: ['first 10', 'sort-by au -r | group-by hole | first 1'],
    seeAlso: ['last', 'sort-by'],
  },
  last: {
    effect: 'pure', summary: 'the last rows of a table',
    synopsis: 'last [n]',
    doc: 'Keep the last N rows (default 5); per group when the table is grouped.',
    examples: ['last 3'],
    seeAlso: ['first'],
  },
  display: {
    effect: 'pure', summary: 'render a typed value for reading',
    synopsis: 'display',
    doc: 'Render the value in the pipe for a person: a table as aligned columns (numbers right-aligned, to 6 significant digits), an array or object as indented JSON. Text passes through.',
    examples: ['from-csv b.csv | describe | display'],
    seeAlso: ['to-csv', 'plot'],
  },
  plot: {
    effect: 'pure', summary: 'chart a column of a table',
    synopsis: 'plot [--kind line|scatter|bar|hist] [--x col] [--y col] [col...]',
    doc: 'Make a chart of a column: one column is y against the row number, two are x and y. A terminal that can show charts draws it; otherwise it prints a sparkline (or histogram bars) with min, max and n.',
    examples: ['plot au', 'plot --kind hist fe'],
    seeAlso: ['display', 'describe'],
  },
  // the doc projection itself (so `man man` / `op op` work)
  man: {
    effect: 'read', summary: 'display the manual for a command',
    synopsis: 'man command',
    doc: 'Display the manual page for COMMAND, rendered from its op descriptor: NAME, SYNOPSIS, the EFFECT class (what it writes, whether it is undoable, how an agent is gated), DESCRIPTION, EXAMPLES, and SEE ALSO.',
    examples: ['man rm', 'man find'],
    seeAlso: ['op', 'which'],
  },
  op: {
    effect: 'read', summary: 'browse the op registry by effect',
    synopsis: ['op [name]', 'op list [--effect=preset] [--writes=facet] [--gate=level]'],
    doc: 'Browse the op registry. With no arguments, list every op with its effect preset. `op list` filters by --effect (pure/read/view/edit/write/egress/destructive), --writes (none/view/doc/fs/net), or --gate (free/confirm/double/always). `op NAME` shows that op\'s manual (same as `man NAME`).',
    examples: ['op', 'op list --writes=fs', 'op list --gate=double', 'op rm'],
    seeAlso: ['man', 'which'],
  },
};

// ── the doc projection: render a descriptor as a man page; browse the registry as a catalog ──
const WRITES_HUMAN = { none: 'no side effects', view: 'changes the session', doc: 'edits the document', fs: 'writes the filesystem', net: 'network / device I/O' };
const REVERSE_HUMAN = { recompute: 'recomputable', snapshot: 'undoable', inverse: 'undoable', none: 'not undoable' };
const GATE_HUMAN = { free: 'runs freely', confirm: 'confirms first', double: 'double-confirms', always: 'always asks' };

// effect → human description (the GCU-distinctive man section: what hand-written pages can't carry)
export function describeEffect(effect) {
  const f = effectFacets(effect);
  return { preset: typeof effect === 'string' ? effect : 'custom', writes: WRITES_HUMAN[f.writes], undo: REVERSE_HUMAN[f.reverse], gate: GATE_HUMAN[gateOf(f)] };
}

// indent every line of `text` by `pad` (blank lines stay blank — no trailing whitespace).
const indent = (text, pad = '    ') => String(text).split('\n').map((l) => (l ? pad + l : l)).join('\n');

// `man <command>` — render the op descriptor as a man page (NAME · SYNOPSIS? · EFFECT · DESCRIPTION · …).
// argv is the executor's: argv[0] is the command itself ('man'), like every builtin's (echo reads
// argv.slice(1)). It used to read argv[0] as the page — so `man ls` showed man's own page, every time.
export async function manCmd(argv, ctx) {
  const name = argv[1];
  if (!name) { await ctx.stderr('usage: man <command>\n'); return 1; }
  const op = GEAS_OPS[name];
  if (!op) { await ctx.stderr(`man: no manual entry for ${name}\n`); return 1; }
  const d = describeEffect(op.effect);
  let s = `NAME\n${indent(`${name} — ${op.summary || ''}`)}\n\n`;
  if (op.synopsis) {
    const forms = Array.isArray(op.synopsis) ? op.synopsis : [op.synopsis];
    s += `SYNOPSIS\n${forms.map((f) => indent(f)).join('\n')}\n\n`;
  }
  s += `EFFECT\n${indent(`${d.preset} · ${d.writes} · ${d.undo} · agent: ${d.gate}`)}\n\n`;
  s += `DESCRIPTION\n${indent(op.doc || op.summary || '')}\n`;
  if (op.examples?.length) s += '\nEXAMPLES\n' + op.examples.map((e) => indent(e)).join('\n') + '\n';
  if (op.seeAlso?.length) s += `\nSEE ALSO\n${indent(op.seeAlso.join(', '))}\n`;
  await ctx.stdout(s);
  return 0;
}

// `op` / `op list [--effect=|--writes=|--gate=]` — the registry as a queryable catalog; `op <name>` → man.
export async function opCmd(argv, ctx) {
  const args = argv.slice(1), head = args[0];                     // argv[0] is 'op' (see manCmd)
  if (head && head !== 'list' && GEAS_OPS[head]) return manCmd(['man', head], ctx);   // `op rm` → man rm
  const rest = head === 'list' ? args.slice(1) : args;
  const filters = {};
  for (const a of rest) { const m = /^--(effect|writes|gate)=(.+)$/.exec(a); if (m) filters[m[1]] = m[2]; }
  const rows = [];
  for (const [name, op] of Object.entries(GEAS_OPS)) {
    const f = effectFacets(op.effect), preset = typeof op.effect === 'string' ? op.effect : 'custom';
    if (filters.effect && preset !== filters.effect) continue;
    if (filters.writes && f.writes !== filters.writes) continue;
    if (filters.gate && gateOf(f) !== filters.gate) continue;
    rows.push([name, preset, op.summary || '']);
  }
  rows.sort((a, b) => a[0].localeCompare(b[0]));
  if (!rows.length) { await ctx.stdout('(no ops match)\n'); return 0; }
  const nw = Math.max(4, ...rows.map((r) => r[0].length)), pw = Math.max(6, ...rows.map((r) => r[1].length));
  await ctx.stdout(rows.map((r) => `${r[0].padEnd(nw)}  ${r[1].padEnd(pw)}  ${r[2]}`).join('\n') + '\n');
  return 0;
}
