// The shell's variables: a Map that also knows which names are readonly.
//
// `readonly` has to hold for every way a shell assigns — `x=1`, `x=1 cmd`, read, for,
// getopts, ${x:=v}, $((x=1)), local, export, unset — so it lives on the map itself:
// set() and delete() on a readonly name throw, and the executor turns the throw into
// bash's message and status 1 (executor.js, _exec). Copies (subshells, pipeline stages,
// $(…), jobs) go through copyEnv and keep the readonly set, as in bash.

export class ShellEnv extends Map {
  constructor(entries, readonly) {
    super(entries);
    this.readonly = new Set(readonly || []);
  }
  set(name, value) {
    // Map's constructor calls set() before this.readonly exists.
    if (this.readonly && this.readonly.has(name)) throw readonlyError(name);
    return super.set(name, value);
  }
  delete(name) {
    if (this.readonly && this.readonly.has(name)) throw readonlyError(name);
    return super.delete(name);
  }
}

export function readonlyError(name) {
  return { exitCode: 1, _readonly: name };
}

// A shell env from whatever a caller passed: a ShellEnv (kept), a Map, or a plain object.
export function toShellEnv(env, readonly) {
  if (env instanceof ShellEnv) return env;
  return new ShellEnv(env instanceof Map ? env : Object.entries(env || {}), readonly);
}

export function copyEnv(env) {
  return new ShellEnv(env, env instanceof ShellEnv ? env.readonly : null);
}
