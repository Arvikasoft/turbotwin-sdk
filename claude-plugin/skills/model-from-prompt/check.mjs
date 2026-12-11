#!/usr/bin/env node
// Checks the JSON that `sculta-3d eval --critique --json` prints for the faults the tool's
// own lint does not report: a part that touches no other part, a part below the ground
// (z < 0), and a script that exports no part. Usage: node check.mjs model.json
// (exit 0 = no fault found)
import { readFileSync } from 'node:fs';

export function check(d) {
  if (!d.ok) return { faults: [`FAIL: ${d.error}`], notes: [] };
  const names = Object.keys(d.parts ?? {});
  if (!names.length) return { faults: ['NO PARTS: the script exports no named part. Name the final parts without a leading _.'], notes: [] };
  const parent = Object.fromEntries(names.map((n) => [n, n]));
  const find = (n) => (parent[n] === n ? n : (parent[n] = find(parent[n])));
  // Only these two kinds touch. A NearGap is a gap of about a millimetre.
  for (const c of d.lint?.contacts ?? []) {
    if ((c.kind === 'FlushContact' || c.kind === 'Intersecting') && c.a in parent && c.b in parent) parent[find(c.a)] = find(c.b);
  }
  const groups = {};
  for (const n of names) (groups[find(n)] ??= []).push(n);
  const faults = [];
  if (Object.keys(groups).length > 1) {
    faults.push(
      `SEPARATE GROUPS: ${JSON.stringify(Object.values(groups))}. The groups do not touch each other. ` +
        'Move the parts until they touch or overlap. If one part is add() of the others, make the others helpers (_name).',
    );
  }
  const lo = [Infinity, Infinity, Infinity];
  const hi = [-Infinity, -Infinity, -Infinity];
  const size = (a, b) => b.map((v, i) => +(v - a[i]).toFixed(3)).join(', ');
  const notes = [];
  for (const n of names) {
    const { bbox_min: a, bbox_max: b } = d.parts[n];
    for (let i = 0; i < 3; i++) (lo[i] = Math.min(lo[i], a[i])), (hi[i] = Math.max(hi[i], b[i]));
    if (a[2] < -0.001) faults.push(`BELOW GROUND: ${n} starts at z=${a[2]}. Use z0= for the bottom of a part.`);
    notes.push(`PART ${n}: size x,y,z ${size(a, b)}; z ${+a[2].toFixed(3)} to ${+b[2].toFixed(3)}`);
  }
  notes.push(`SIZE of the whole model x,y,z: ${size(lo, hi)} (script units: metres unless the script sets units())`);
  for (const f of d.lint?.findings ?? []) notes.push(`LINT ${f.severity} ${f.code} ${f.part}: ${f.message}`);
  for (const w of d.warnings ?? []) notes.push(`WARNING ${w}`);
  return { faults, notes };
}

if (process.argv[2] === '--selftest') {
  const part = (z) => ({ bbox_min: [0, 0, z], bbox_max: [1, 1, z + 1] });
  const d = { ok: true, parts: { a: part(0), b: part(1), c: part(-2) }, lint: { contacts: [{ a: 'a', b: 'b', kind: 'FlushContact' }] } };
  const { faults } = check(d);
  if (faults.length !== 2 || !faults[0].startsWith('SEPARATE') || !faults[1].startsWith('BELOW GROUND: c')) throw new Error(faults.join('\n'));
  if (check({ ok: false, error: 'x' }).faults[0] !== 'FAIL: x') throw new Error('error case');
  if (!check({ ok: true, parts: {} }).faults[0].startsWith('NO PARTS')) throw new Error('empty case');
  d.lint.contacts.push({ a: 'b', b: 'c', kind: 'NearGap' });
  if (!check(d).faults[0].startsWith('SEPARATE')) throw new Error('a near gap is not contact');
  console.log('selftest ok');
} else if (process.argv[2]) {
  const { faults, notes } = check(JSON.parse(readFileSync(process.argv[2], 'utf8')));
  for (const line of [...faults, ...notes]) console.log(line);
  console.log(faults.length ? `${faults.length} fault(s)` : 'OK: all parts touch and no part is below the ground');
  process.exit(faults.length ? 1 : 0);
} else {
  console.error('usage: node check.mjs <the JSON file from sculta-3d eval --critique --json>');
  process.exit(2);
}
