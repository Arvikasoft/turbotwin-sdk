// Writes the 10k-row asset-register CSV fixture for manual e2e runs.
// Usage: node scripts/gen-fixture.mjs [rows] [outfile]
import { writeFileSync } from 'node:fs';
import { genAssetRegisterCsv } from '../dist/testdata.js';

const rows = Number(process.argv[2] ?? 10000);
const out = process.argv[3] ?? `asset-register-${rows}.csv`;
writeFileSync(out, genAssetRegisterCsv(rows));
console.log(`wrote ${out} (${rows} rows)`);
