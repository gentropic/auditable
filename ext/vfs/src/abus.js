import { Backend } from './backend.js';
import { VFSError } from './error.js';

// An A-Bus-proxy VFS backend. Forwards every operation to a remote VFS
// service (the Auditable Works `works` service) over an A-Bus connection.
//
// Duck-typed on the bus handle: it only ever calls `bus.call(address, args)`,
// so @gcu/vfs takes no dependency on @gcu/abus — any object with a matching
// `.call()` works.
//
//   new AbusBackend({ bus, service: 'works', root: '' })
//
// `root` is prepended to every path before the remote call, so the backend
// can be mounted at one VFS path while addressing a different subtree of the
// remote filesystem (mount at /projects/self, root '/projects/<realname>').
class AbusBackend extends Backend {
  static type = 'abus';

  constructor(config) {
    super();
    this._bus = config.bus;
    this._service = config.service || 'works';
    this._root = config.root || '';
  }

  // Mount-relative path (leading slash) → remote workspace path.
  _remote(p) {
    return this._root + p;
  }

  // A remote VFSError arrives as a bus error carrying its code in data.code
  // (@gcu/abus 0.2.0+); rethrow it as the VFSError it was, so ENOENT stays
  // ENOENT here too — exists(), create-if-missing and errno-mapping callers
  // (a guest OS over 9p) depend on it.
  async _call(member, args) {
    try {
      return await this._bus.call({ to: this._service, path: '/', interface: 'VFS', member }, args);
    } catch (e) {
      const code = e && e.data && typeof e.data.code === 'string' ? e.data.code : null;
      if (code) throw new VFSError(code, args && args[0], e.message);
      throw e;
    }
  }

  async readFile(p, encoding) {
    return this._call('Read', [this._remote(p), encoding]);
  }

  async writeFile(p, content) {
    await this._call('Write', [this._remote(p), content]);
  }

  async readdir(p) {
    return this._call('List', [this._remote(p)]);
  }

  async stat(p) {
    return this._call('Stat', [this._remote(p)]);
  }

  // Use the service's Exists directly — avoids depending on ENOENT error
  // codes surviving the A-Bus round-trip (the base Backend.exists would).
  async exists(p) {
    return this._call('Exists', [this._remote(p)]);
  }

  async mkdir(p) {
    await this._call('MkDir', [this._remote(p)]);
  }

  async unlink(p) {
    await this._call('Delete', [this._remote(p)]);
  }

  async rmdir(p) {
    await this._call('Delete', [this._remote(p)]);
  }

  async rename(oldP, newP) {
    await this._call('Move', [this._remote(oldP), this._remote(newP)]);
  }

  // Ranged I/O. The service answers a range read even when its own backend
  // can't seek (it slices shell-side, so only the range crosses the bus), and
  // a range write splices shell-side when it must.
  async readRange(p, offset, length) {
    return this._call('ReadRange', [this._remote(p), offset, length]);
  }

  async writeRange(p, offset, bytes) {
    await this._call('WriteRange', [this._remote(p), offset, bytes]);
  }

  async truncate(p, size) {
    await this._call('Truncate', [this._remote(p), size]);
  }

  get persistent() { return true; }
  get rangeReadable() { return true; }
  get rangeWritable() { return true; }
}

export { AbusBackend };
