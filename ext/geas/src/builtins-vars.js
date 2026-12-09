// unset, readonly, alias, unalias, type: the shell's names, as bash has them.
//
// Readonly names live on the variable map itself (vars.js), so every way of assigning
// refuses them; aliases are a Map on the shell context that the parser reads (parser.js,
// _expandAlias). type answers in bash's order: alias, keyword, function, builtin.

// Words the parser treats as syntax at the start of a command.
export const SHELL_KEYWORDS = new Set([
  'if', 'then', 'else', 'elif', 'fi', 'case', 'esac', 'for', 'while', 'until',
  'do', 'done', 'in', '{', '}', '!', '[[', ']]',
]);

const _NAME_RE = /^[A-Za-z_][A-Za-z0-9_]*$/;

// 'text' in single quotes, safe to paste back into the shell
export function shellQuote(s) {
  return `'${String(s).replace(/'/g, `'\\''`)}'`;
}

// Leading -xyz flags out of argv, up to `--` or the first operand.
function _flags(argv, allowed, cmd) {
  const flags = new Set();
  let i = 1;
  for (; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--') { i++; break; }
    if (!/^-[A-Za-z]+$/.test(a)) break;
    for (const ch of a.slice(1)) {
      if (!allowed.includes(ch)) return { bad: `${cmd}: -${ch}: invalid option` };
      flags.add(ch);
    }
  }
  return { flags, rest: argv.slice(i) };
}

// unset [-v|-f] NAME... — with neither, a variable, or a function if there's no variable.
async function _unset(argv, ctx) {
  const f = _flags(argv, 'vf', 'unset');
  if (f.bad) { await ctx.stderr(`${f.bad}\nunset: usage: unset [-f] [-v] [name ...]\n`); return 2; }
  const fnOnly = f.flags.has('f') && !f.flags.has('v');
  const varOnly = f.flags.has('v');
  let status = 0;
  for (const name of f.rest) {
    if (fnOnly) { ctx.functions.delete(name); continue; }
    if (!_NAME_RE.test(name)) {
      await ctx.stderr(`unset: \`${name}': not a valid identifier\n`);
      status = 1;
      continue;
    }
    if (ctx.env.readonly && ctx.env.readonly.has(name)) {
      await ctx.stderr(`unset: ${name}: cannot unset: readonly variable\n`);
      status = 1;
      continue;
    }
    if (ctx.env.has(name) || varOnly) ctx.env.delete(name);
    else ctx.functions.delete(name);
  }
  return status;
}

// readonly [-p] [NAME[=VALUE]...]
async function _readonly(argv, ctx) {
  const f = _flags(argv, 'p', 'readonly');
  if (f.bad) { await ctx.stderr(`${f.bad}\nreadonly: usage: readonly [-p] [name[=value] ...]\n`); return 2; }
  const ro = ctx.env.readonly;
  if (!ro) { await ctx.stderr('readonly: this shell has no readonly support\n'); return 1; }
  if (f.rest.length === 0) {
    for (const name of [...ro].sort()) {
      await ctx.stdout(ctx.env.has(name)
        ? `readonly ${name}=${shellQuote(ctx.env.get(name))}\n`
        : `readonly ${name}\n`);
    }
    return 0;
  }
  let status = 0;
  for (const arg of f.rest) {
    const eq = arg.indexOf('=');
    const name = eq < 0 ? arg : arg.slice(0, eq);
    if (!_NAME_RE.test(name)) {
      await ctx.stderr(`readonly: \`${arg}': not a valid identifier\n`);
      status = 1;
      continue;
    }
    if (eq >= 0) {
      if (ro.has(name)) {
        await ctx.stderr(`readonly: ${name}: readonly variable\n`);
        status = 1;
        continue;
      }
      ctx.env.set(name, arg.slice(eq + 1));
    }
    ro.add(name);
  }
  return status;
}

// alias [-p] [NAME[=VALUE]...]
async function _alias(argv, ctx) {
  const f = _flags(argv, 'p', 'alias');
  if (f.bad) { await ctx.stderr(`${f.bad}\nalias: usage: alias [-p] [name[=value] ... ]\n`); return 2; }
  const show = async (name) => ctx.stdout(`alias ${name}=${shellQuote(ctx.aliases.get(name))}\n`);
  if (f.rest.length === 0 || f.flags.has('p')) {
    for (const name of [...ctx.aliases.keys()].sort()) await show(name);
    if (f.rest.length === 0) return 0;
  }
  let status = 0;
  for (const arg of f.rest) {
    const eq = arg.indexOf('=');
    if (eq < 0) {
      if (ctx.aliases.has(arg)) await show(arg);
      else { await ctx.stderr(`alias: ${arg}: not found\n`); status = 1; }
      continue;
    }
    const name = arg.slice(0, eq);
    if (!name || /[\s/$`=\\'"|&;<>()]/.test(name)) {
      await ctx.stderr(`alias: \`${name}': invalid alias name\n`);
      status = 1;
      continue;
    }
    ctx.aliases.set(name, arg.slice(eq + 1));
  }
  return status;
}

// unalias [-a] NAME...
async function _unalias(argv, ctx) {
  const f = _flags(argv, 'a', 'unalias');
  if (f.bad) { await ctx.stderr(`${f.bad}\nunalias: usage: unalias [-a] name [name ...]\n`); return 2; }
  if (f.flags.has('a')) { ctx.aliases.clear(); return 0; }
  if (f.rest.length === 0) { await ctx.stderr('unalias: usage: unalias [-a] name [name ...]\n'); return 2; }
  let status = 0;
  for (const name of f.rest) {
    if (!ctx.aliases.delete(name)) { await ctx.stderr(`unalias: ${name}: not found\n`); status = 1; }
  }
  return status;
}

// What NAME is, in the order the shell looks: alias, keyword, function, builtin.
export function describeName(name, ctx) {
  const out = [];
  if (ctx.aliases && ctx.aliases.has(name)) out.push({ kind: 'alias', text: ctx.aliases.get(name) });
  if (SHELL_KEYWORDS.has(name)) out.push({ kind: 'keyword' });
  if (ctx.functions.has(name)) out.push({ kind: 'function', text: ctx.functions.get(name)._text });
  if (ctx.builtins.has(name)) out.push({ kind: 'builtin' });
  return out;
}

// type [-t] [-a] [-p] [-P] NAME...
async function _type(argv, ctx) {
  const f = _flags(argv, 'tapPf', 'type');
  if (f.bad) { await ctx.stderr(`${f.bad}\ntype: usage: type [-afptP] name [name ...]\n`); return 2; }
  const terse = f.flags.has('t');
  const all = f.flags.has('a');
  const pathOnly = f.flags.has('p') || f.flags.has('P');   // only files: geas has none on a PATH
  const noFns = f.flags.has('f');
  let status = 0;
  for (const name of f.rest) {
    let found = describeName(name, ctx);
    if (noFns) found = found.filter((d) => d.kind !== 'function');
    if (pathOnly) { if (!found.length) status = 1; continue; }
    if (found.length === 0) {
      if (!terse) await ctx.stderr(`type: ${name}: not found\n`);
      status = 1;
      continue;
    }
    for (const d of all ? found : found.slice(0, 1)) {
      if (terse) { await ctx.stdout(`${d.kind === 'keyword' ? 'keyword' : d.kind}\n`); continue; }
      switch (d.kind) {
        case 'alias':    await ctx.stdout(`${name} is aliased to \`${d.text}'\n`); break;
        case 'keyword':  await ctx.stdout(`${name} is a shell keyword\n`); break;
        case 'function': await ctx.stdout(`${name} is a function\n${d.text ? d.text.trim() + '\n' : ''}`); break;
        case 'builtin':  await ctx.stdout(`${name} is a shell builtin\n`); break;
      }
    }
  }
  return status;
}

export function varBuiltins() {
  return {
    unset:    _unset,
    readonly: _readonly,
    alias:    _alias,
    unalias:  _unalias,
    type:     _type,
  };
}
