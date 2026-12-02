// the files the bench's STAR93 wrote to C:\BENCH\OUT, copied out of the disk image as w31_NAME (wfwbench.mjs does this
// itself for the usual ones; this is for any other, from a VM left as it was)
//   node tools/starstereo/test/86box/getout.mjs <image> NAME...
import fs from 'node:fs';
import { Fat16 } from './fat16.mjs';
const f = new Fat16(process.argv[2]);
for (const n of process.argv.slice(3)) {
  const b = f.read('BENCH\\OUT\\' + n) || f.read('\\BENCH\\OUT\\' + n);
  if (b) fs.writeFileSync('w31_' + n, b);
  console.log(n, b ? b.length : 'none');
}
fs.closeSync(f.fd);
