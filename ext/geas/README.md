# @gcu/geas

geas (pronounced *gesh*) — the GCU shell. POSIX-syntax baseline with typed-pipe extensions. Async-native, VFS-bound, terminal-frontend-agnostic, worker-runnable.

> Etymology: Irish *geas* (plural *geasa*) — a magical binding obligation that must be obeyed. A shell *commands* the system; the system is *bound* to perform.

Part of the [GCU](https://github.com/gentropic/auditable) stack.

## Status

**v0.0.4** — POSIX-shape shell: lexer + parser + executor + ~120 builtins (sed, grep and most of coreutils, checked against GNU) + streaming, byte-clean pipes and files + three terminal adapters + worker harness + typed pipes + pkg + ed.

What's here:

- **Lexer** — POSIX-shape tokenizer. Words preserve quoting and expansions verbatim. Token types: `WORD`, `OPERATOR`, `IO_NUMBER`, `NEWLINE`, `HEREDOC_BODY`, `EOF`. Comments, line continuations, quoting (single/double), `$var`, `${var}`, `$(cmd)`, `` `cmd` `` all handled. Here-doc bodies are captured at the next newline; `<<-` strips leading tabs; quoted delimiters mark bodies for no-expansion.
- **Parser** — Recursive-descent over a simplified POSIX shell grammar. Simple commands (assignments + words + redirects), pipelines (`|`), and-or chains (`&&`/`||`), lists (`;`/`&`/newline), brace groups, subshells, `if`/`elif`/`else`/`fi`, `for`/`while`/`until`/`case`, function definitions, trailing redirects on compound commands.
- **Executor** — interprets the AST against a context (VFS, env, stdin/stdout/stderr). Implements: pipelines, redirections (`>`, `>>`, `<`, `2>&1`, `<<EOF`, `<<<` here-strings), brace expansion (`a{b,c}`, `{1..10}`, `{a..z..2}`, `{01..10}`), command substitution, parameter expansion (`${var:-default}`, `${var:offset:length}`, `${var/pat/sub}`, `${#var}`), arithmetic (`$(())`), conditionals (`[ ]`, `test`), all control-flow constructs (`break N` / `continue N` included), `set -e` / `set -o pipefail` / `set -u` / `set -x`, exit-code propagation, error-trap handling.
- **Builtins** — about 120 commands, with GNU's options (`man <command>` for each):
  - text: `cat` `head` `tail` `wc` `grep`/`egrep`/`fgrep` `sed` `sort` `uniq` `cut` `paste` `join` `comm` `tr` `tac` `rev` `nl` `fold` `expand` `unexpand` `split` `shuf` `tee` `xargs` `od` `cmp` `base64` `md5sum` `sha1sum` `sha256sum` `sha512sum` `cksum`
  - files: `ls` `tree` `find` `stat` `du` `df` `cp` `mv` `rm` `rmdir` `unlink` `mkdir` `ln` `touch` `truncate` `mktemp` `realpath` `readlink` `basename` `dirname`, and the archives (`tar` `zip`/`unzip` `gzip` `xz` `zstd` `bzip2` and their readers)
  - shell and system: `echo` `printf` `test`/`[` `read` `set` `export` `local` `shift` `getopts` `eval` `source`/`.` `command` `which` `cd` `pwd` `env` `printenv` `exit` `return` `break` `continue` `expr` `seq` `yes` `sleep` `timeout` `date` `whoami` `uname` `nproc` `clear`
  - GCU: `pkg` (workspace package manager), `profile`, `ed` (POSIX line editor), `man` / `op` (the command catalog), and the typed commands (`from-csv` `to-csv` `from-json` `to-json` `where` `select` `calc` `sort-by` `group-by` `agg` `describe` `first` `last` `display` `plot`)
  - **Checked against GNU**: `test/fixtures/geas-gnu-parity.json` is a corpus of 369 cases recorded from GNU sed 4.9, grep 3.0, coreutils 8.32 and diffutils, replayed by `test/geas-gnu-parity.test.mjs`.
- **Streaming, byte-clean I/O** (`src/stream.js`) — pipes carry bytes (or text, or typed values); only the terminal and `$(…)` decode, as UTF-8. Files are read a chunk at a time (`createReadStream` where the backend streams, `readRange` where it seeks), so `grep x huge.log` never holds the file; `tail` on a seekable file reads only its end; `> file` writes as the command produces output. A stage that finishes closes its input, so `yes | head -1` or `big | grep -m1 x` stops the producer. `read` takes one record off a stream and leaves the rest.
- **Interrupt** — Ctrl+C stops the running command line (status 130). Each command line runs under its own AbortSignal (`shell.interrupt()` aborts it); the executor checks it at every node it runs, every chunk read and every write, and lets the event loop in every ~25 ms so the keypress (or, in a worker, the `interrupt` message) gets a turn even in `while :; do :; done`. A builtin busy in pure computation never reaches a checkpoint, and nothing can stop JavaScript from outside: a second Ctrl+C, or Ctrl+\, kills the worker (`client.kill()`), and given `spawnWorker` the client starts a new one with the state of the last finished command line (variables, functions, options, cwd). `runForeground(client, adapter, line)` wires the keys for a REPL; the geas tool and the Works terminal use it.
- **Background jobs and signals** (`src/jobs.js`) — `cmd &` runs cmd concurrently with the shell, in a copy of its state (as a subshell), with no stdin and a signal of its own: Ctrl+C doesn't reach it, `kill` does. `$!`, `$$`, `jobs`, `wait` (`-n`), `fg`, `bg`, `kill` (HUP INT QUIT KILL TERM; status 128 + the number), `ps`, `pgrep`, `pkill`, `killall`. A job is a task inside the shell, not a process: its pid comes from the shell's own range (10001 up), and a job stuck in pure computation can only be stopped by killing the worker. A host can plug a process table in (`createShell({ processes: { list, kill } })`) for `ps -e`, `kill <pid>` and `pkill` to reach — Works doesn't have a shared one yet (each terminal has its own process manager).
- **trap** — `trap ACTION SIG` for HUP INT QUIT TERM, EXIT and ERR. When a signal ends a command and its trap is set, the trap runs and the command line goes on with the next command, as in bash; `''` ignores the signal. The signal is a resettable `ShellSignal` (stream.js), and a delivery runs the trap once however many pipeline stages it interrupted. Subshells, pipeline stages, `$(…)` and jobs start with only the ignored signals and run their own EXIT trap as they end.
- **Three terminal adapters** — `createHeadlessAdapter()` (in-memory, for tests + MCP), `createTermAdapter()` (for [@gcu/term](https://github.com/gentropic/auditable/tree/main/ext/term)), `createXtermAdapter()` (for xterm.js — the Works default).
- **Worker harness** — `setupGeasWorker()` + `createGeasClient()` for running geas inside a Web Worker with main-thread proxying. VFS proxy via `serveVFS()` / `createVfsClient()` so the worker sees the same workspace VFS the main thread does.
- **Typed pipes** — opt-in extension over POSIX: builtins can produce *typed* values and pipes preserve the structure across the next builtin if it also opts in. Untyped builtins see the value's text (a table reads as CSV). Tables carry typed columns (numbers are numbers, inferred by `from-csv`); expressions in `where`, `calc` and `agg` are [@gcu/expr](../expr), inlined into the bundle:

  ```
  from-csv blocks.csv | calc 'ton = vol * sg' | where 'fe > 30' \
    | group-by rock | agg n=count 'ton=sum(ton)' 'fe=wmean(fe, ton)' | sort-by ton:desc | display
  ```

What's deferred:

- **The rest of job control.** Background jobs, `jobs`/`wait`/`fg`/`bg`/`kill` and `trap` are built (above); still missing: Ctrl+Z / `kill -STOP` / `kill -CONT` (a job is an async task, and stopping one midway needs a pause point the executor doesn't have yet), `disown`, and jobs as real workers ([@gcu/proc](https://github.com/gentropic/auditable/tree/main/ext/proc)), which would let KILL stop a job stuck in pure computation. A Works-wide process table (so `ps`/`kill` reach other terminals and the workbench's workers) is a design still to discuss.
- **`top`** — process-table TTY builtin against `ctx.pm`. Refreshes a static table at a 2 s interval (`-d` configurable). Columns: PID, PPID, COMMAND, MODE (function / service / shell / daemon), STATUS, UPTIME, MSGS, IO-IN, IO-OUT. Header: active workers / `navigator.hardwareConcurrency`, JS heap (Chrome only via `performance.memory.usedJSHeapSize`), VFS quota usage per mount (`navigator.storage.estimate()` + per-mount walk), A-Bus calls/min if the broker is reachable. Skips CPU% (browsers don't expose per-worker CPU time; faking it would mislead). An `htop`-style Works surface (bars, kill-from-keypress, per-peer A-Bus subscription counts) is a follow-up, not in this scope.
- **`@gcu/coreutils` extraction.** Builtins live inside geas today. Promoting them to their own package would let other shells reuse them and would deduplicate the alias prefixes that pkg also carries.
- **`awk`.** Not written yet; `sed`, `cut`, `paste`, `join` and the typed commands cover much of what it's used for.
- **Still missing from the shell language:** `declare`/`typeset`, `shopt`, `select`, `time`, process substitution (`<(…)`). An alias defined inside a sourced file or `eval` takes effect after it, since geas reads the whole text before running it (bash reads a command at a time). `chmod`/`chown` don't apply — the VFS has no permission bits.
- **`!` history expansion** (`!!`, `!$`, `!42`) — bash/zsh shape; not in POSIX. Low priority.
- **Bash-specific arrays** (`${arr[@]}`, `${arr[*]}`) — deliberately not implemented; geas targets the portable POSIX subset.
- **Subshell process isolation.** `( cmd )` runs in the same JS context with the env restored after; a true subshell would `pm.spawn` a fresh worker. Cosmetic difference until someone writes `( exec 1>>log )` in production.

## Usage

```js
import { tokenize, parse } from '@gcu/geas';

const tokens = tokenize('ls -l /home | grep arthur');
// → [{type:'WORD', value:'ls', pos:{…}}, {type:'WORD', value:'-l', …},
//    {type:'WORD', value:'/home', …}, {type:'OPERATOR', value:'|', …},
//    {type:'WORD', value:'grep', …}, {type:'WORD', value:'arthur', …},
//    {type:'EOF', …}]

const ast = parse('if test -f foo; then cat foo; fi');
// → { type:'Program', commands:[ { type:'IfClause', cond:…, then:…, … } ] }
```

The parser also accepts a pre-tokenized array, so you can introspect tokens
before parsing:

```js
const tokens = tokenize(source);
// ...do something with tokens...
const ast = parse(tokens);
```

## Design

See `project_geas_shell.md` in the project's private memory for the full design rationale. Public summary:

- **POSIX-syntax baseline** so muscle memory transfers
- **Typed pipes opt-in** as the killer feature (carries sadpan Tables / natra ndarrays end-to-end when both ends are GCU-aware; falls back to text otherwise)
- **VFS-native**: all paths through `@gcu/vfs`
- **Async-native**: every command is async; pipes await
- **Sandboxable**: every shell instance has a principal; VFS permissions enforced
- **Worker-runnable**: geas itself runs in a worker (UI never blocks); spawns sub-workers for heavy commands

## License

MIT.
