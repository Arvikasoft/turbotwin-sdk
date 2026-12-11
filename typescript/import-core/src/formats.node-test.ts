/**
 * Cross-format regression matrix: ONE logical dataset rendered as CSV, TSV,
 * XLSX, JSON and JSONL must transform to IDENTICAL import output (twins,
 * properties, relationships, geo) through the same MappingSpec.
 *
 * This is the net that catches adapter drift — delimiter detection, SheetJS
 * cell typing, dot-path flattening, string-vs-native values — as one
 * invariant, instead of per-format expectations that rot independently.
 * (IFC is deliberately absent: it projects to a different sheet shape and has
 * its own suite in ifc.node-test.ts.)
 */
import assert from 'node:assert/strict';
import { test } from 'vite-plus/test';
import * as XLSX from 'xlsx';

import {
  parseSourceAsync,
  profileSource,
  transformSource,
  MappingSpecSchema,
  type MappingSpecInput,
  type ValidationContext,
} from './index';

const PUMP_DTMI = 'dtmi:test:Pump;1';

const context: ValidationContext = {
  models: [
    {
      dtmi: PUMP_DTMI,
      properties: [
        { name: 'displayName', type: 'string' },
        { name: 'power', type: 'double' },
        { name: 'active', type: 'boolean' },
        { name: 'installed', type: 'dateTime' },
      ],
      relationships: [],
    },
  ],
  // The Site column resolves to these pre-existing parents (slugified ids).
  existingTwinIds: new Set(['north', 'south']),
};

// The canonical rows. Values picked to stress each adapter's typing: numbers
// (xlsx keeps native, csv reads strings), booleans, ISO datetimes, lat/lon,
// and a parent reference column.
const ROWS = [
  {
    Tag: 'P-100',
    Name: 'Feed pump',
    Site: 'North',
    power: 55.5,
    active: true,
    installed: '2024-03-01T00:00:00Z',
    lat: 59.33,
    lon: 18.06,
  },
  {
    Tag: 'P-200',
    Name: 'Return pump',
    Site: 'North',
    power: 30,
    active: false,
    installed: '2023-11-15T00:00:00Z',
    lat: 59.34,
    lon: 18.07,
  },
  {
    Tag: 'P-300',
    Name: 'Booster',
    Site: 'South',
    power: 75.25,
    active: true,
    installed: '2025-01-20T00:00:00Z',
    lat: 59.35,
    lon: 18.08,
  },
];
const COLUMNS = Object.keys(ROWS[0]) as (keyof (typeof ROWS)[0])[];

function renderDelimited(delim: string): string {
  const lines = [COLUMNS.join(delim)];
  for (const row of ROWS) lines.push(COLUMNS.map((c) => String(row[c])).join(delim));
  return lines.join('\n');
}

function renderXlsx(): Uint8Array {
  const wb = XLSX.utils.book_new();
  // Sheet named like the other formats' base name so one spec fits all.
  XLSX.utils.book_append_sheet(wb, XLSX.utils.json_to_sheet(ROWS), 'pumps');
  return new Uint8Array(XLSX.write(wb, { type: 'array', bookType: 'xlsx' }));
}

const RENDITIONS: { name: string; data: string | Uint8Array }[] = [
  { name: 'pumps.csv', data: renderDelimited(',') },
  { name: 'pumps.tsv', data: renderDelimited('\t') },
  { name: 'pumps.xlsx', data: renderXlsx() },
  { name: 'pumps.json', data: JSON.stringify(ROWS) },
  { name: 'pumps.jsonl', data: ROWS.map((r) => JSON.stringify(r)).join('\n') },
];

const spec: MappingSpecInput = {
  version: 1,
  entities: [
    {
      sheet: 'pumps',
      target: { mode: 'existing', dtmi: PUMP_DTMI },
      twinId: { from: 'Tag' },
      displayName: { from: 'Name' },
      properties: [
        { column: 'power', property: 'power', coerce: { type: 'double' } },
        { column: 'active', property: 'active', coerce: { type: 'boolean' } },
        { column: 'installed', property: 'installed', coerce: { type: 'datetime' } },
      ],
      relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Site', resolve: 'twinId' } }],
      geo: { latFrom: 'lat', lonFrom: 'lon' },
    },
  ],
};

/** The comparable essence of a transform: parsed chunk payloads, order-stable. */
function essence(result: ReturnType<typeof transformSource>) {
  return {
    counts: result.counts,
    twins: result.twinChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.digitalTwins),
    relationships: result.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships),
    rowStatuses: result.rowResults.map((r) => r.status),
  };
}

test('format matrix: csv/tsv/xlsx/json/jsonl transform to identical output', async () => {
  const parsedSpec = MappingSpecSchema.parse(spec);
  const results = new Map<string, ReturnType<typeof essence>>();

  for (const r of RENDITIONS) {
    const source = await parseSourceAsync({ name: r.name, data: r.data });
    assert.equal(source.sheets.length, 1, `${r.name}: expected one sheet`);
    assert.equal(source.sheets[0].name, 'pumps', `${r.name}: sheet name`);
    assert.deepEqual(source.sheets[0].columns, COLUMNS, `${r.name}: columns`);
    assert.equal(source.sheets[0].rows.length, ROWS.length, `${r.name}: row count`);

    const profile = await profileSource(source);
    assert.equal(profile.sheets[0].rowCount, ROWS.length, `${r.name}: profiled rows`);

    const result = transformSource(parsedSpec, source, { context });
    const errors = result.specIssues.filter((i) => i.severity === 'error');
    assert.deepEqual(errors, [], `${r.name}: spec errors`);
    results.set(r.name, essence(result));
  }

  const [baselineName, baseline] = [...results.entries()][0];
  for (const [name, got] of results) {
    assert.deepEqual(got, baseline, `${name} diverges from ${baselineName}`);
  }
  // And the baseline itself is right: every row imported, typed, and related.
  assert.equal(
    baseline.rowStatuses.every((s) => s === 'ok'),
    true,
  );
  assert.equal(baseline.twins.length, ROWS.length);
});
