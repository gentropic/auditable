// ESM face of the shared .gcupkg packer (the code is pack-gcupkg.cjs — see there).
import packer from './pack-gcupkg.cjs';
export const { packGcupkg, sriOfBytes } = packer;
