// Copyright (c) 2026 SP9TKN, MIT license (see COPYING).
//
// Checks the calibration math of the web configurator (the MATH block of
// docs/index.html) against the vectors written by check_wx_calib.py.
//   node check_page_math.js <docs/index.html> <vectors.json>
const fs = require('fs');
const [page, vectorFile] = process.argv.slice(2);
const html = fs.readFileSync(page, 'utf8');
const block = html.split('/*MATH-START*/')[1].split('/*MATH-END*/')[0];
const M = new Function(block + '; return {calApply};')();
const data = JSON.parse(fs.readFileSync(vectorFile, 'utf8'));
const tables = {};
for (const [name, rows] of Object.entries(data.tables)) {
  tables[name] = rows.map(([t, dT, dH, dP]) => ({t, dT, dH, dP}));
}
let maxErr = 0, fails = 0;
for (const v of data.vectors) {
  const r = M.calApply(tables[v.table], v.flags, v.t_raw, v.rh_raw, v.p_raw, v.level);
  const err = Math.max(Math.abs(r[0] - v.t), Math.abs(r[1] - v.rh), Math.abs(r[2] - v.p));
  maxErr = Math.max(maxErr, err);
  if (err > 1e-9) {
    fails++;
    if (fails <= 5) console.log('FAIL', v, r);
  }
}
console.log(`check_page_math: ${data.vectors.length} corrections (max difference page vs float64: ${maxErr.toExponential(1)}), ${fails} failed`);
process.exit(fails || !data.vectors.length ? 1 : 0);
