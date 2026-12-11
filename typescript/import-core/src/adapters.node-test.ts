/**
 * Adapter registry contract — what a third-party format adapter can rely on:
 * registration routes sniffing + parsing, collisions fail loudly, the sync
 * path rejects async adapters fast, and .json root-claiming delegates.
 */
import assert from 'node:assert/strict';
import { test } from 'vite-plus/test';
import { fingerprintSource } from './profile';
import {
  mergeSources,
  parseSource,
  parseSourceAsync,
  registerSourceAdapter,
  sniffKind,
  sourceAdapters,
  type ParsedSource,
} from './adapters';

test('registered adapter: sniffs by extension and parses via both entry points', async () => {
  registerSourceAdapter({
    kind: 'fake-fixed',
    extensions: ['fakefixed'],
    parse: (input): ParsedSource => ({
      kind: 'fake-fixed',
      name: input.name,
      sheets: [{ name: 'rows', columns: ['a'], rows: [{ a: String(input.data) }] }],
    }),
  });

  assert.equal(sniffKind('plant.fakefixed'), 'fake-fixed');
  assert.ok(sourceAdapters().some((a) => a.kind === 'fake-fixed'));

  const sync = parseSource({ name: 'plant.fakefixed', data: 'x' });
  assert.equal(sync.kind, 'fake-fixed');
  assert.equal(sync.sheets[0].rows[0].a, 'x');

  const viaAsync = await parseSourceAsync({ name: 'plant.fakefixed', data: 'y' });
  assert.equal(viaAsync.sheets[0].rows[0].a, 'y');

  // Explicit kind wins over extension sniffing, as for built-ins.
  const explicit = parseSource({ name: 'renamed.bin', data: 'z', kind: 'fake-fixed' });
  assert.equal(explicit.kind, 'fake-fixed');
});

test('async adapter: sync parseSource fails fast, parseSourceAsync works', async () => {
  let started = 0;
  registerSourceAdapter({
    kind: 'fake-async',
    extensions: ['fakeasync'],
    async: true,
    parse: async (input): Promise<ParsedSource> => {
      started++;
      return { kind: 'fake-async', name: input.name, sheets: [] };
    },
  });

  assert.throws(() => parseSource({ name: 'a.fakeasync', data: 'x' }), /parse it with parseSourceAsync/);
  assert.equal(started, 0, 'sync path must not start an async parse');

  const parsed = await parseSourceAsync({ name: 'a.fakeasync', data: 'x' });
  assert.equal(parsed.kind, 'fake-async');
  assert.equal(started, 1);
});

test('binary adapter rejects string input with a clear error', async () => {
  registerSourceAdapter({
    kind: 'fake-bin',
    extensions: ['fakebin'],
    binary: true,
    parse: (input): ParsedSource => ({ kind: 'fake-bin', name: input.name, sheets: [] }),
  });
  await assert.rejects(() => parseSourceAsync({ name: 'a.fakebin', data: 'not binary' }), /must be binary/);
  const ok = await parseSourceAsync({ name: 'a.fakebin', data: new Uint8Array([1]) });
  assert.equal(ok.kind, 'fake-bin');
});

test('collisions and malformed registrations fail loudly', () => {
  assert.throws(
    () => registerSourceAdapter({ kind: 'csv', extensions: ['nope'], parse: () => ({}) as ParsedSource }),
    /kind 'csv' is already registered/,
  );
  assert.throws(
    () => registerSourceAdapter({ kind: 'fake-ext-clash', extensions: ['csv'], parse: () => ({}) as ParsedSource }),
    /extension '\.csv' is already claimed by 'csv'/,
  );
  assert.throws(
    () =>
      registerSourceAdapter({
        kind: 'fake-half-json',
        extensions: ['fakehalf'],
        parse: () => ({}) as ParsedSource,
        sniffJsonRoot: () => false,
      }),
    /must be provided together/,
  );
});

test('json root-claiming: a .json file routes to the claiming adapter', () => {
  registerSourceAdapter({
    kind: 'fake-cityish',
    extensions: ['fakecity'],
    parse: (input): ParsedSource => ({ kind: 'fake-cityish', name: input.name, sheets: [] }),
    sniffJsonRoot: (root) =>
      typeof root === 'object' && root !== null && (root as { type?: unknown }).type === 'FakeCity',
    parseJsonValue: (root, name): ParsedSource => ({
      kind: 'fake-cityish',
      name,
      sheets: [{ name: 'objects', columns: ['id'], rows: [{ id: (root as { id?: unknown }).id }] }],
    }),
  });

  const claimed = parseSource({
    name: 'model.json',
    data: JSON.stringify({ type: 'FakeCity', id: 'b1' }),
  });
  assert.equal(claimed.kind, 'fake-cityish');
  assert.equal(claimed.sheets[0].rows[0].id, 'b1');

  // Ordinary JSON is untouched by claimers.
  const plain = parseSource({ name: 'rows.json', data: JSON.stringify([{ a: 1 }]) });
  assert.equal(plain.kind, 'json');
});

test('unknown extension error lists registry extensions', () => {
  assert.throws(() => parseSource({ name: 'mystery.xyz', data: '' }), /\.csv.*\.parquet/s);
});

const csv = (name: string, data: string) => parseSource({ name, data });

test('mergeSources: one file comes back as it is, so its template still matches', () => {
  const one = csv('collar.csv', 'hole_id,x\nDH-1,1\n');
  assert.equal(mergeSources([one]), one);
});

test('mergeSources: each file is a sheet named after it, whatever order they arrive in', async () => {
  const collar = csv('collar.csv', 'hole_id,x\nDH-1,1\n');
  const survey = csv('survey.csv', 'hole_id,depth\nDH-1,10\nDH-1,20\n');
  const merged = mergeSources([survey, collar]);
  assert.equal(merged.kind, 'csv');
  assert.equal(merged.name, 'collar.csv + survey.csv');
  assert.deepEqual(
    merged.sheets.map((s) => [s.name, s.rows.length]),
    [
      ['collar', 1],
      ['survey', 2],
    ],
  );
  const again = mergeSources([collar, survey]);
  assert.deepEqual(
    again.sheets.map((s) => s.name),
    merged.sheets.map((s) => s.name),
  );
  // the template key of a set of files is the same next month, and differs from either file alone
  assert.equal(await fingerprintSource(again), await fingerprintSource(merged));
  assert.notEqual(await fingerprintSource(merged), await fingerprintSource(collar));
});

test('mergeSources: sheet names never collide', () => {
  const book = (name: string, ...sheets: string[]): ParsedSource => ({
    kind: 'xlsx',
    name,
    sheets: sheets.map((s) => ({ name: s, columns: ['a'], rows: [{ a: 1 }] })),
  });
  const names = (...sources: ParsedSource[]) => mergeSources(sources).sheets.map((s) => s.name);
  // a one-sheet workbook's 'Sheet1' says nothing, so it takes the file's name
  assert.deepEqual(names(book('a.xlsx', 'Sheet1'), book('b.xlsx', 'Sheet1')), ['a', 'b']);
  assert.deepEqual(names(book('a.xlsx', 'Assay', 'Survey'), book('b.xlsx', 'Assay', 'Survey')), [
    'Assay',
    'Survey',
    'b - Assay',
    'b - Survey',
  ]);
  // the same file name in two formats
  assert.deepEqual(names(csv('a.csv', 'x\n1\n'), parseSource({ name: 'a.tsv', data: 'x\n1\n' })), ['a', 'a (2)']);
});

test('mergeSources: different formats make a mixed source, and a colon stays out of a sheet name', () => {
  const merged = mergeSources([csv('a:b.csv', 'x\n1\n'), parseSource({ name: 'c.jsonl', data: '{"x":1}\n' })]);
  assert.equal(merged.kind, 'mixed');
  assert.equal(merged.sheets[0].name, 'a-b');
});
