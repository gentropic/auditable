// lamina's sample block model — ONE generator for every place that shows it: lamina's File → Open sample,
// the DD-60 edition's MENU → OPEN SAMPLE, and the manual's cover (cover/lcd.mjs). Deterministic (a fixed-seed
// LCG), so every number the manual quotes from it holds on every machine.
//
// 60 × 50 × 40 blocks of 10 × 10 × 5 m from (620000, 7780000, 400): 120,000 rows, written bench by bench from
// the LOWEST (k = 0 → Z = 400). One orebody, centred a little below mid-height. Weathering comes from the TOP:
// OXIDE in the upper quarter of the model, TRANSITION below it, SULPHIDE beneath; a block with no copper or
// gold to speak of is WASTE whatever its depth. ZONE is Z1 at the top to Z5 at the bottom, in 40 m bands.

/** @returns {string} the CSV text (header + 120,000 rows, '\n' line ends, no trailing newline) */
export function sampleBlockModel() {
  let s = 987654321;
  const rnd = () => (s = (s * 1103515245 + 12345) & 0x7fffffff, s / 0x7fffffff);
  const randn = () => { let u = 0, v = 0; while (!u) u = rnd(); while (!v) v = rnd(); return Math.sqrt(-2 * Math.log(u)) * Math.cos(2 * Math.PI * v); };
  const nx = 60, ny = 50, nz = 40, x0 = 620000, y0 = 7780000, z0 = 400, cx = nx / 2, cy = ny / 2, cz = nz * 0.45;
  const rows = ['ID,X,Y,Z,dx,dy,dz,Au_gpt,Cu_pct,Ag_gpt,Fe_pct,density,ore_pct,recovery,LITO,ZONE'];
  let id = 1;
  for (let k = 0; k < nz; k++) for (let j = 0; j < ny; j++) for (let i = 0; i < nx; i++) {
    const dxi = (i - cx) / nx, dyj = (j - cy) / ny, dzk = (k - cz) / nz;
    const ore = Math.exp(-(dxi * dxi * 4 + dyj * dyj * 4 + dzk * dzk * 6) * 3);
    const cu = Math.max(0, ore * 1.8 * Math.exp(0.5 * randn()) - 0.02), au = Math.max(0, ore * 1.2 * Math.exp(0.6 * randn()) - 0.01);
    const ag = Math.max(0, cu * 8 * Math.exp(0.4 * randn())), fe = Math.max(1, 8 + ore * 12 + 2 * randn());
    const dens = 2.55 + ore * 0.35 + 0.03 * randn(), rec = Math.min(98, Math.max(60, 78 + ore * 14 + 2 * randn()));
    const orep = Math.min(1, Math.max(0, ore * 1.2));
    const depth = (nz - 1 - k) / nz;   // 0 at the top bench — weathering works down from the surface
    const lito = (cu < 0.05 && au < 0.05) ? 'WASTE' : depth < 0.25 ? 'OXIDE' : depth < 0.45 ? 'TRANSITION' : 'SULPHIDE';
    rows.push([id++, x0 + i * 10, y0 + j * 10, z0 + k * 5, 10, 10, 5, au.toFixed(3), cu.toFixed(3), ag.toFixed(2), fe.toFixed(2), dens.toFixed(3), orep.toFixed(3), rec.toFixed(1), lito, 'Z' + (1 + Math.min(4, Math.floor(depth * 5)))].join(','));
  }
  return rows.join('\n');
}
