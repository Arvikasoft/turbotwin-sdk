import assert from 'node:assert/strict';
import { test } from 'vite-plus/test';
import * as XLSX from 'xlsx';

import { parseSource } from './index';
import './xlsx-codepages';

test('xlsx resolves to the SheetJS CDN line (>= 0.20.3), not npm 0.18.x', () => {
  // npm's xlsx stops at 0.18.5 (GHSA-4r6h-8v6p-xvw6, GHSA-5pgg-2g8v-p4x9).
  assert.ok(XLSX.version.localeCompare('0.20.3', undefined, { numeric: true }) >= 0, `xlsx ${XLSX.version}`);
});

test('legacy .xls in a non-1252 codepage decodes (xlsx-codepages)', () => {
  // SheetJS writes BIFF5 as codepage 1252; retag it 1251 and swap in the
  // cp1251 bytes of "Привет" (same length, so the container stays valid).
  const wb = XLSX.utils.book_new();
  XLSX.utils.book_append_sheet(wb, XLSX.utils.aoa_to_sheet([['Name'], ['ABCDEF']]), 'S');
  const buf = Buffer.from(XLSX.write(wb, { bookType: 'biff5', type: 'buffer' }));
  const codepage = buf.indexOf(Buffer.from([0x42, 0x00, 0x02, 0x00])); // CODEPAGE record, 2-byte body
  assert.ok(codepage > 0 && buf.readUInt16LE(codepage + 4) === 1252);
  buf.writeUInt16LE(1251, codepage + 4);
  Buffer.from([0xcf, 0xf0, 0xe8, 0xe2, 0xe5, 0xf2]).copy(buf, buf.indexOf('ABCDEF'));

  const src = parseSource({ name: 'legacy.xls', data: new Uint8Array(buf) });
  assert.deepEqual(src.sheets[0].rows, [{ Name: 'Привет' }]); // "Ïðèâåò" without the table
});
