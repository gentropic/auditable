// The unary tests shared by `test` / `[` (builtins.js) and `[[ ]]` (executor.js), so the
// two can't drift apart. Each returns an exit status: 0 true, 1 false, 2 not an operator.

export const COND_UNARY_OPS = new Set([
  '-z', '-n', '-e', '-a', '-f', '-d', '-s', '-r', '-w', '-x', '-v',
]);

export async function condUnary(op, val, ctx) {
  switch (op) {
    case '-z': return val.length === 0 ? 0 : 1;
    case '-n': return val.length > 0 ? 0 : 1;
    // -v NAME: the variable is set (to anything, even '')
    case '-v': return ctx.env && ctx.env.has(val) ? 0 : 1;
    case '-e': case '-a': case '-f': case '-d': case '-s': case '-r': case '-w': case '-x': {
      if (!ctx.vfs) return 1;
      let st;
      try { st = await ctx.vfs.stat(_condPath(val, ctx)); } catch { return 1; }
      // the VFS has no permission bits: anything that exists is readable, writable, runnable
      if (op === '-f') return st.type === 'file' ? 0 : 1;
      if (op === '-d') return st.type === 'directory' ? 0 : 1;
      if (op === '-s') return (st.size ?? 0) > 0 ? 0 : 1;
      return 0;
    }
  }
  return 2;
}

function _condPath(p, ctx) {
  const full = p.startsWith('/') ? p : ((ctx.cwd || '/').replace(/\/$/, '') + '/' + p);
  const stack = [];
  for (const seg of full.split('/')) {
    if (seg === '' || seg === '.') continue;
    if (seg === '..') { stack.pop(); continue; }
    stack.push(seg);
  }
  return '/' + stack.join('/');
}
