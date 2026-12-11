/**
 * The runnable P0 check: profile → spec → validate → transform → chunking → apply.
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import * as XLSX from 'xlsx';
import {
  applyTransform,
  draftModelFromSheet,
  modelInfoFromDraft,
  modelInfosFromTables,
  reportFromTransform,
  buildImportReportCsv,
  createdTwinIds,
  coerceCell,
  fingerprintSource,
  isCollectedRowsDescription,
  linkLossLines,
  mergeSources,
  parseCollectedRows,
  MappingSpecSchema,
  RelationshipMappingSchema,
  parseSource,
  profileSource,
  slugifyTwinId,
  transformSource,
  validateMapping,
  type MappingSpecInput,
  type ModelInfo,
  type SpecIssue,
  type ValidationContext,
} from './index';
import { genAssetRegisterCsv, genTwoSheetJson } from './testdata';

const PUMP_DTMI = 'dtmi:test:Pump;1';
const SITE_DTMI = 'dtmi:test:Site;1';

const context: ValidationContext = {
  models: [
    {
      dtmi: PUMP_DTMI,
      properties: [
        { name: 'displayName', type: 'string' },
        { name: 'temperature', type: 'double' },
        { name: 'status', type: 'string' },
        { name: 'installed', type: 'dateTime' },
      ],
      relationships: [],
    },
    {
      dtmi: SITE_DTMI,
      properties: [{ name: 'displayName', type: 'string' }],
      relationships: [{ name: 'contains', targetDtmi: PUMP_DTMI }],
    },
  ],
  existingTwinIds: new Set(Array.from({ length: 37 }, (_, i) => `site-${i + 1}`)),
};

function pumpSpec(overrides: Partial<MappingSpecInput> = {}): MappingSpecInput {
  return {
    version: 1,
    entities: [
      {
        sheet: 'assets',
        target: { mode: 'existing', dtmi: PUMP_DTMI },
        twinId: { from: 'Tag' },
        displayName: { from: 'Name' },
        properties: [
          {
            column: 'temp_f',
            property: 'temperature',
            coerce: { type: 'double', unit: { from: 'degF', to: 'degC' } },
          },
          { column: 'status', property: 'status', coerce: { type: 'string' } },
          { column: 'installed', property: 'installed', coerce: { type: 'datetime' } },
        ],
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Site', resolve: 'twinId' } }],
        geo: { latFrom: 'lat', lonFrom: 'lon' },
      },
    ],
    ...overrides,
  };
}

test('csv adapter + profile: types, uniqueness, fingerprint', async () => {
  const src = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(500) });
  assert.equal(src.sheets.length, 1);
  assert.equal(src.sheets[0].rows.length, 500);
  assert.deepEqual(src.sheets[0].columns, ['Tag', 'Name', 'Site', 'temp_f', 'status', 'lat', 'lon', 'installed']);

  const profile = await profileSource(src);
  const col = (name: string) => profile.sheets[0].columns.find((c) => c.name === name)!;
  assert.equal(col('Tag').uniqueRatio, 1);
  assert.equal(col('Tag').inferredType, 'string');
  assert.equal(col('temp_f').inferredType, 'number');
  assert.equal(col('status').inferredType, 'enum');
  assert.ok(col('status').enumValues!.includes('Running'));
  assert.equal(col('lat').inferredType, 'latlon');
  assert.equal(col('installed').inferredType, 'datetime');
  assert.equal(profile.rowCountEstimate, 500);

  // fingerprint: stable across content changes, sensitive to column renames
  const fp1 = await fingerprintSource(src);
  const fp2 = await fingerprintSource(parseSource({ name: 'other.csv', data: genAssetRegisterCsv(50) }));
  assert.equal(fp1, fp2); // same sheet name (derived) + columns
  const renamed = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(50).replace('Tag,', 'AssetTag,') });
  assert.notEqual(await fingerprintSource(renamed), fp1);
});

test('single-column csv parses (no delimiter to detect)', () => {
  const src = parseSource({ name: 'sites.csv', data: 'SiteName\nSite 1\nSite 2\n' });
  assert.equal(src.sheets[0].rows.length, 2);
  assert.deepEqual(src.sheets[0].columns, ['SiteName']);
});

test('json adapter: multi-sheet + dot-path flattening', () => {
  const src = parseSource({ name: 'export.json', data: genTwoSheetJson(10, 3) });
  assert.deepEqual(
    src.sheets.map((s) => s.name),
    ['Pumps', 'Sites'],
  );
  assert.ok(src.sheets[1].columns.includes('region.country'));
  assert.equal(src.sheets[1].rows[0]['region.country'], 'SE');
});

test('xlsx adapter round-trip', () => {
  const wb = XLSX.utils.book_new();
  XLSX.utils.book_append_sheet(wb, XLSX.utils.json_to_sheet([{ Tag: 'A-1', v: 2 }]), 'Assets');
  const data = XLSX.write(wb, { type: 'array', bookType: 'xlsx' }) as ArrayBuffer;
  const src = parseSource({ name: 'wb.xlsx', data });
  assert.equal(src.sheets[0].name, 'Assets');
  assert.deepEqual(src.sheets[0].rows[0], { Tag: 'A-1', v: 2 });
});

test('spec schema: defaults + rejection', () => {
  const spec = MappingSpecSchema.parse(pumpSpec());
  assert.equal(spec.options.conflictMode, 'MergeExisting'); // a spec with no mode never replaces existing twins
  assert.equal(spec.options.chunkBytes, 2_000_000);
  assert.equal(spec.entities[0].twinId.transform, 'slugify');
  assert.equal(spec.entities[0].properties[0].provenance, 'human');
  assert.throws(() => MappingSpecSchema.parse({ ...pumpSpec(), version: 2 }));
});

test('slugify + cell coercion', () => {
  assert.equal(slugifyTwinId('Site 5'), 'site-5');
  assert.equal(slugifyTwinId('  P-101 / Main '), 'p-101-main');
  assert.equal(slugifyTwinId('--x--'), 'x');
  assert.equal(coerceCell('212', { type: 'double', unit: { from: 'degF', to: 'degC' } }).value, 100);
  assert.equal(coerceCell('yes', { type: 'boolean' }).value, true);
  const bad = coerceCell('3.7', { type: 'integer' });
  assert.equal(bad.value, null);
  assert.match(bad.warning!, /not an integer/);
  const unknownUnit = coerceCell('5', { type: 'double', unit: { from: 'furlong', to: 'm' } });
  assert.equal(unknownUnit.value, 5);
  assert.match(unknownUnit.warning!, /unknown unit conversion/);
});

test('transform 10k rows: counts, chunk budget, ordering, determinism', () => {
  const source = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(10000) });
  const spec = MappingSpecSchema.parse(pumpSpec({ options: { chunkBytes: 500_000 } }));

  const run = () => transformSource(spec, source, { context });
  const t1 = run();

  assert.equal(t1.counts.twins, 10000);
  assert.equal(t1.counts.relationships, 10000);
  assert.equal(t1.counts.skippedRows, 0);
  assert.equal(t1.counts.creates, 10000); // none of the pumps exist yet
  assert.equal(t1.counts.overwrites, 0);
  assert.equal(t1.modelsJson, null);
  assert.equal(t1.specIssues.length, 0);
  assert.ok(
    t1.rowResults.every((r) => r.status === 'ok'),
    'no row warnings expected',
  );
  assert.ok(t1.twinChunks.length > 1, 'expected multiple twin chunks at 500k budget');

  const enc = new TextEncoder();
  for (const chunk of [...t1.twinChunks, ...t1.relationshipChunks]) {
    assert.ok(enc.encode(chunk).length <= 500_000, 'chunk exceeds budget');
    JSON.parse(chunk);
  }

  const firstChunk = JSON.parse(t1.twinChunks[0]);
  const firstTwin = firstChunk.digitalTwinsGraph.digitalTwins[0];
  assert.equal(firstTwin.$dtId, 'p-00001');
  assert.equal(firstTwin.$metadata.$model, PUMP_DTMI);
  assert.equal(firstTwin.displayName, 'Pump 1');
  // generator: i=1 → 163.1 °F → 72.833… °C
  assert.ok(Math.abs(firstTwin.temperature - ((163.1 - 32) * 5) / 9) < 1e-9);
  assert.equal(firstTwin.$turboTwin.locationMode, 'Static');
  assert.ok(Number.isFinite(firstTwin.$turboTwin.location.latitude));

  const firstRel = JSON.parse(t1.relationshipChunks[0]).digitalTwinsGraph.relationships[0];
  assert.equal(firstRel.$relationshipName, 'contains');
  assert.equal(firstRel.$targetId, 'p-00001');
  assert.match(firstRel.$sourceId, /^site-\d+$/);

  // idempotency: identical input → byte-identical output
  const t2 = run();
  assert.deepEqual(t1.twinChunks, t2.twinChunks);
  assert.deepEqual(t1.relationshipChunks, t2.relationshipChunks);
});

test('cross-sheet relationships resolve through the other sheet twin id', () => {
  const source = parseSource({ name: 'export.json', data: genTwoSheetJson(20, 4) });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'Pumps',
        target: { mode: 'existing', dtmi: PUMP_DTMI },
        twinId: { from: 'Tag' },
        relationships: [
          {
            name: 'contains',
            direction: 'in',
            otherEnd: { fromColumn: 'SiteCode', crossSheet: { sheet: 'Sites', keyColumn: 'SiteCode' } },
          },
        ],
      },
      {
        sheet: 'Sites',
        target: { mode: 'existing', dtmi: SITE_DTMI },
        twinId: { from: 'SiteName' },
      },
    ],
  });
  const t = transformSource(spec, source, { context });
  assert.equal(t.counts.twins, 24);
  assert.equal(t.counts.relationships, 20);
  const rel = JSON.parse(t.relationshipChunks[0]).digitalTwinsGraph.relationships[0];
  assert.equal(rel.$sourceId, 'site-1'); // slug of SiteName, not the S-1 code
});

test('validation: unknown dtmi blocks, missing column warns, report csv', () => {
  const source = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(20) });

  const badModel = MappingSpecSchema.parse(pumpSpec());
  (badModel.entities[0].target as { mode: string; dtmi: string }).dtmi = 'dtmi:test:Nope;1';
  const r1 = validateMapping(badModel, source, context);
  assert.equal(r1.ok, false);
  assert.ok(r1.specIssues.some((i) => i.severity === 'error' && /does not exist/.test(i.message)));

  const badColumn = MappingSpecSchema.parse(pumpSpec());
  badColumn.entities[0].properties.push({
    column: 'nope',
    property: 'temperature',
    provenance: 'human',
  });
  const r2 = validateMapping(badColumn, source, context);
  assert.equal(r2.ok, true);
  assert.ok(r2.specIssues.some((i) => i.severity === 'warning' && /column 'nope'/.test(i.message)));

  const csv = buildImportReportCsv(r2);
  assert.equal(csv.split('\n').length, 1 + r2.specIssues.length + 20);
});

test('proposeNew drafts are augmented to cover the spec mappings', () => {
  // Live failure 2026-07-03: an AI draft without a displayName Property plus a
  // displayName mapping fails the whole twin chunk (UpdateExisting is strict).
  const source = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(5) });
  const spec = MappingSpecSchema.parse(pumpSpec());
  spec.entities[0].target = {
    mode: 'proposeNew',
    draft: {
      '@id': 'dtmi:test:NewPump;1',
      '@type': 'Interface',
      '@context': 'dtmi:dtdl:context;3',
      contents: [{ '@type': 'Property', name: 'temperature', schema: 'double' }],
    },
  };
  spec.entities[0].relationships = [
    { name: 'feeds', direction: 'out', otherEnd: { fromColumn: 'Site', resolve: 'twinId' }, provenance: 'manual' },
  ] as never;

  const t = transformSource(spec, source, { context });
  // proposeNew emits a models doc; a non-dtmi:import draft keeps its @id.
  assert.equal(t.counts.models, 1);
  const draft = JSON.parse(t.modelsJson!).digitalTwinsModels[0];
  assert.equal(draft['@id'], 'dtmi:test:NewPump;1');
  const names = draft.contents.map((c: { name: string }) => c.name);
  assert.ok(names.includes('displayName'), 'displayName property injected');
  assert.ok(names.includes('status'), 'mapped property injected');
  assert.equal(names.filter((n: string) => n === 'temperature').length, 1, 'existing content not duplicated');
  assert.ok(
    draft.contents.some((c: { name: string; '@type': string }) => c.name === 'feeds' && c['@type'] === 'Relationship'),
    'out-relationship injected on the source draft',
  );
  const installed = draft.contents.find((c: { name: string }) => c.name === 'installed');
  assert.equal(installed.schema, 'dateTime', 'coerce type mapped to DTDL schema');
  // The input spec's draft is caller state (studio React state) — never mutated.
  const inputDraft = (spec.entities[0].target as unknown as { draft: { contents: unknown[] } }).draft;
  assert.equal(inputDraft.contents.length, 1);
});

test('displayName onto an existing model without the property is dropped with a warning', () => {
  const source = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(5) });
  const spec = MappingSpecSchema.parse(pumpSpec());
  const bareContext: ValidationContext = {
    models: [
      {
        dtmi: PUMP_DTMI,
        properties: [
          { name: 'temperature', type: 'double' },
          { name: 'status', type: 'string' },
          { name: 'installed', type: 'dateTime' },
        ],
        relationships: [],
      },
    ],
  };
  const t = transformSource(spec, source, { context: bareContext });
  assert.ok(
    t.specIssues.some((i) => i.severity === 'warning' && i.message.includes('displayName mapping skipped')),
    'warning surfaced',
  );
  const firstTwin = JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins[0];
  assert.equal('displayName' in firstTwin, false, 'displayName not emitted for unwritable model');
});

test('reusing an import-owned model with a superset of properties queues add_model_property extensions, not a drop (issue #472)', () => {
  // A CSV-only `dtmi:import:Site;1` (just `displayName`, from an earlier plain
  // CSV import) gets reused by a later IFC import mapping GlobalId/Name/IfcClass
  // onto it. dtmi:import:* is import-owned, so the missing 'IfcClass' property
  // must be queued for extension (add_model_property) instead of silently
  // warned-and-dropped — the module rejects an unextended chunk mid-apply
  // ("Property 'IfcClass' is not defined in model ...") and rolls it back.
  const SITE_IMPORT_DTMI = 'dtmi:import:Site;1';
  const csv = ['GlobalId,Name,IfcClass', 'g-1,Wall A,IfcWall', 'g-2,Wall B,IfcWall'].join('\n');
  const source = parseSource({ name: 'ifc_elements.csv', data: csv });
  const ctx: ValidationContext = {
    models: [{ dtmi: SITE_IMPORT_DTMI, properties: [{ name: 'displayName', type: 'string' }], relationships: [] }],
  };
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'ifc_elements',
        target: { mode: 'existing', dtmi: SITE_IMPORT_DTMI },
        twinId: { from: 'GlobalId', transform: 'none' },
        displayName: { from: 'Name' },
        properties: [{ column: 'IfcClass', property: 'IfcClass', coerce: { type: 'string' } }],
      },
    ],
  });

  const t = transformSource(spec, source, { context: ctx });

  assert.deepEqual(t.modelPropertyAdds, [{ dtmi: SITE_IMPORT_DTMI, name: 'IfcClass', schema: 'string' }]);
  assert.equal(
    t.specIssues.some((i) => i.severity === 'error'),
    false,
    'non-blocking — not a spec error',
  );
  assert.ok(
    t.specIssues.some(
      (i) => i.severity === 'warning' && i.message.includes('IfcClass') && i.message.includes('will be added'),
    ),
    'warning explains the extension, not a silent drop',
  );
  // The mapped value is still written onto the twin (contrast: dropped displayName below).
  const firstTwin = JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins[0];
  assert.equal(firstTwin.IfcClass, 'IfcWall');
  // displayName is ALREADY defined on the model — nothing queued for it.
  assert.equal(
    t.modelPropertyAdds!.some((a) => a.name === 'displayName'),
    false,
  );
});

test('reusing an import-owned model missing displayName queues it for extension instead of dropping', () => {
  const dtmi = 'dtmi:import:BareImport;1';
  const csv = ['Tag,Name,status', 'a-1,Asset A,Running', 'a-2,Asset B,Stopped'].join('\n');
  const source = parseSource({ name: 'assets.csv', data: csv });
  const ctx: ValidationContext = {
    models: [{ dtmi, properties: [{ name: 'status', type: 'string' }], relationships: [] }],
  };
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'assets',
        target: { mode: 'existing', dtmi },
        twinId: { from: 'Tag' },
        displayName: { from: 'Name' },
        properties: [{ column: 'status', property: 'status', coerce: { type: 'string' } }],
      },
    ],
  });

  const t = transformSource(spec, source, { context: ctx });

  assert.deepEqual(
    t.modelPropertyAdds!.filter((a) => a.name === 'displayName'),
    [{ dtmi, name: 'displayName', schema: 'string' }],
  );
  assert.ok(
    !t.specIssues.some((i) => i.message.includes('displayName mapping skipped')),
    'import-owned models get extended, not dropped',
  );
  const firstTwin = JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins[0];
  assert.equal(firstTwin.displayName, 'Asset A', 'displayName still written — extension, not drop');
});

test('crossSheet-less relationships resolve RAW twin ids (IFC GlobalIds)', () => {
  // 2026-07-03: slugifying the FK value silently dropped every relationship
  // when the referenced entity keeps ids raw (transform 'none').
  const csv = [
    'GlobalId,Name,ParentGlobalId',
    '2O2Fr$t4X7Zf8NOew3FLOH,Project,',
    '0BTBFw6f90Nfh9rP1dlXr2,Plan 1,2O2Fr$t4X7Zf8NOew3FLOH',
    '1kTvXnbbzCWw8lcMd1dR4o,Vägg-201,0BTBFw6f90Nfh9rP1dlXr2',
  ].join('\n');
  const source = parseSource({ name: 'spatial.csv', data: csv });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'spatial',
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Spatial;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'GlobalId', transform: 'none' },
        properties: [],
        relationships: [
          { name: 'contains', direction: 'in', otherEnd: { fromColumn: 'ParentGlobalId' }, provenance: 'ai' },
        ],
      },
    ],
  });
  const t = transformSource(spec, source);
  assert.equal(t.counts.relationships, 2, 'both parent references resolve');
  const rels = t.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships);
  assert.deepEqual(
    rels.map((r: { $sourceId: string; $targetId: string }) => [r.$sourceId, r.$targetId]),
    [
      ['2O2Fr$t4X7Zf8NOew3FLOH', '0BTBFw6f90Nfh9rP1dlXr2'],
      ['0BTBFw6f90Nfh9rP1dlXr2', '1kTvXnbbzCWw8lcMd1dR4o'],
    ],
    'raw GlobalIds preserved end-to-end',
  );
});

test('applyTransform: stage order, progress, cancellation', async () => {
  const fake = { modelsJson: 'M', twinChunks: ['T1', 'T2'], relationshipChunks: ['R1'] };
  const stages: string[] = [];
  const outcome = await applyTransform(fake, {
    callReducer: async (_json, stage) => {
      stages.push(stage);
    },
  });
  assert.deepEqual(stages, ['models', 'twins', 'twins', 'relationships']);
  assert.deepEqual(outcome, { completedChunks: 4, totalChunks: 4, cancelled: false });

  let calls = 0;
  const cancelled = await applyTransform(fake, {
    callReducer: async () => {
      calls += 1;
    },
    isCancelled: () => calls >= 2,
  });
  assert.equal(cancelled.cancelled, true);
  assert.equal(cancelled.completedChunks, 2);
});

test('applyTransform: model property extensions run first, and are skipped when the caller opts out', async () => {
  const fake = {
    modelsJson: 'M',
    twinChunks: ['T1'],
    relationshipChunks: ['R1'],
    modelPropertyAdds: [{ dtmi: 'dtmi:import:Site;1', name: 'IfcClass', schema: 'string' }],
  };
  const calls: string[] = [];
  const outcome = await applyTransform(fake, {
    addModelProperty: async (add) => {
      calls.push(`add:${add.dtmi}:${add.name}`);
    },
    callReducer: async (_json, stage) => {
      calls.push(stage);
    },
  });
  assert.deepEqual(calls, ['add:dtmi:import:Site;1:IfcClass', 'models', 'twins', 'relationships']);
  assert.deepEqual(outcome, { completedChunks: 4, totalChunks: 4, cancelled: false });

  // A caller that doesn't implement addModelProperty (e.g. an older MCP build)
  // just skips the extensions — same graph-stage behavior as before the fix.
  const noExtendCalls: string[] = [];
  const noExtendOutcome = await applyTransform(fake, {
    callReducer: async (_json, stage) => {
      noExtendCalls.push(stage);
    },
  });
  assert.deepEqual(noExtendCalls, ['models', 'twins', 'relationships']);
  assert.deepEqual(noExtendOutcome, { completedChunks: 3, totalChunks: 3, cancelled: false });
});

test('create-vs-overwrite guardrail flags rows against existing twin ids', () => {
  const source = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(3) });
  const spec = MappingSpecSchema.parse(pumpSpec());
  const ctx: ValidationContext = {
    ...context,
    existingTwinIds: new Set(['p-00002', ...context.existingTwinIds!]),
  };
  const t = transformSource(spec, source, { context: ctx });
  assert.equal(t.counts.creates, 2);
  assert.equal(t.counts.overwrites, 1);
  const overwriting = t.rowResults.find((r) => r.twinId === 'p-00002');
  assert.equal(overwriting!.action, 'overwrite');
  assert.equal(t.rowResults.find((r) => r.twinId === 'p-00001')!.action, 'create');
  // no context → no action, zero counts
  const noCtx = transformSource(spec, source);
  assert.equal(noCtx.counts.creates + noCtx.counts.overwrites, 0);
  assert.equal(noCtx.rowResults[0].action, undefined);
  const csv = buildImportReportCsv(validateMapping(spec, source, ctx));
  assert.match(csv.split('\n')[0], /action/);
});

test('derived entities: parent hierarchy from a flat file on a blank project', () => {
  const source = parseSource({ name: 'assets.csv', data: genAssetRegisterCsv(500, 37) });
  const siteDraft = draftModelFromSheet({
    sheetName: 'Sites',
    columns: [
      { name: 'Site', inferredType: 'string', nonNullRatio: 1, uniqueRatio: 0.1, samples: [], enumValues: null },
    ],
  });
  const pumpProfileColumns = [
    {
      name: 'temp_f',
      inferredType: 'number' as const,
      nonNullRatio: 1,
      uniqueRatio: 0.5,
      samples: [],
      enumValues: null,
    },
    {
      name: 'installed',
      inferredType: 'datetime' as const,
      nonNullRatio: 1,
      uniqueRatio: 0.3,
      samples: [],
      enumValues: null,
    },
  ];
  const pumpDraft = draftModelFromSheet({ sheetName: 'assets', columns: pumpProfileColumns });

  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'Sites (derived)',
        derivedFrom: { sheet: 'assets', column: 'Site' },
        target: { mode: 'proposeNew', draft: siteDraft },
        twinId: { from: 'Site' },
        displayName: { from: 'Site' },
      },
      {
        sheet: 'assets',
        target: { mode: 'proposeNew', draft: pumpDraft },
        twinId: { from: 'Tag' },
        displayName: { from: 'Name' },
        properties: [{ column: 'temp_f', property: 'temp_f', coerce: { type: 'double' } }],
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Site', resolve: 'twinId' } }],
      },
    ],
  });

  // blank project: no models, no existing twins
  const t = transformSource(spec, source, { context: { models: [], existingTwinIds: new Set() } });
  assert.equal(t.specIssues.filter((i) => i.severity === 'error').length, 0);
  assert.equal(t.counts.twins, 500 + 37); // pumps + derived sites
  assert.equal(t.counts.relationships, 500); // every pump contained by its site
  assert.equal(t.counts.models, 2); // both drafts emitted
  // derived site twin ids slug-match the FK column, so no unresolved warnings
  assert.ok(t.rowResults.every((r) => r.status !== 'error'));
  assert.ok(!t.rowResults.some((r) => r.messages.some((m) => /not found/.test(m))));
  const models = JSON.parse(t.modelsJson!).digitalTwinsModels;
  assert.equal(models.length, 2);

  // name collision with a real sheet is a spec error
  const bad = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'assets',
        derivedFrom: { sheet: 'assets', column: 'Site' },
        target: { mode: 'proposeNew', draft: siteDraft },
        twinId: { from: 'Site' },
      },
    ],
  });
  const tBad = transformSource(bad, source);
  assert.ok(tBad.specIssues.some((i) => i.severity === 'error' && /collides/.test(i.message)));
});

test('draftModelFromSheet + modelInfoFromDraft round-trip', () => {
  const draft = draftModelFromSheet({
    sheetName: 'asset register',
    columns: [
      { name: 'temp_f', inferredType: 'number', nonNullRatio: 1, uniqueRatio: 1, samples: [], enumValues: null },
      {
        name: 'installed at',
        inferredType: 'datetime',
        nonNullRatio: 1,
        uniqueRatio: 1,
        samples: [],
        enumValues: null,
      },
      { name: '2nd-owner', inferredType: 'string', nonNullRatio: 1, uniqueRatio: 1, samples: [], enumValues: null },
    ],
    excludeColumns: ['temp_f'],
  });
  assert.equal(draft['@id'], 'dtmi:import:AssetRegister;1');
  const info = modelInfoFromDraft(draft)!;
  assert.ok(info.properties.some((p) => p.name === 'displayName'));
  assert.ok(info.properties.some((p) => p.name === 'installed_at' && p.type === 'dateTime'));
  assert.ok(info.properties.some((p) => p.name === 'p_2nd_owner')); // leading digit sanitized
  assert.ok(!info.properties.some((p) => p.name === 'temp_f')); // excluded
  assert.ok(info.relationships.some((r) => r.name === 'contains')); // hierarchy-ready
});

test('contains cycle detection', () => {
  const csv = 'Id,Parent\na,b\nb,a\n';
  const source = parseSource({ name: 'loop.csv', data: csv });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'loop',
        target: { mode: 'existing', dtmi: PUMP_DTMI },
        twinId: { from: 'Id' },
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Parent', resolve: 'twinId' } }],
      },
    ],
  });
  const t = transformSource(spec, source, { context });
  // A warning (never a blocking error) that names the path.
  assert.ok(
    t.specIssues.some((i) => i.severity === 'warning' && /cycle: ([ab]) → [ab] → \1/.test(i.message)),
    JSON.stringify(t.specIssues),
  );
});

test('date coercion: Excel serials + micros-since-epoch server contract', () => {
  // Values are MICROS since epoch (the core module import drops ISO strings
  // silently — as_i64() → None). 46357 = 2026-12-01; the naive
  // new Date('46357') parse meant year 46357.
  const micros = (y: number, m: number, d: number, h = 0, min = 0) => Date.UTC(y, m, d, h, min) * 1000;
  assert.equal(coerceCell(46357, { type: 'date' }).value, micros(2026, 11, 1));
  assert.equal(coerceCell('45925', { type: 'date' }).value, micros(2025, 8, 25));
  assert.equal(coerceCell(45925.5, { type: 'datetime' }).value, micros(2025, 8, 25, 12));
  assert.ok(coerceCell(99999999, { type: 'date' }).warning, 'out-of-range serial warns');
  assert.equal(
    coerceCell('2026-12-01', { type: 'date' }).value,
    micros(2026, 11, 1),
    'ISO date strings are UTC calendar dates',
  );
  assert.equal(
    coerceCell(new Date(2026, 11, 1), { type: 'date' }).value,
    micros(2026, 11, 1),
    'Date instances use LOCAL calendar date (xlsx cellDates)',
  );
  assert.equal(coerceCell('2026-12-01T12:30:00Z', { type: 'datetime' }).value, micros(2026, 11, 1, 12, 30));
});

test('xlsx adapter delivers date-formatted cells as Dates (cellDates)', () => {
  const ws = XLSX.utils.aoa_to_sheet(
    [
      ['Tag', 'Commissioned'],
      ['A1', new Date(2026, 11, 1)],
    ],
    { cellDates: true } as never,
  );
  const buf = XLSX.write({ SheetNames: ['Data'], Sheets: { Data: ws } }, { type: 'array', bookType: 'xlsx' });
  const src = parseSource({ name: 'fleet.xlsx', data: new Uint8Array(buf as ArrayBuffer) });
  const cell = src.sheets[0].rows[0].Commissioned;
  assert.ok(cell instanceof Date, `expected Date, got ${typeof cell}: ${String(cell)}`);
  assert.equal(coerceCell(cell, { type: 'date' }).value, Date.UTC(2026, 11, 1) * 1000);
});

test('otherEnd.template targets existing project twins verbatim', () => {
  const csv = ['Tag,Area', 'P-001,10300', 'P-002,99999'].join('\n');
  const source = parseSource({ name: 'tags.csv', data: csv });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'tags',
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Tag;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'Tag' },
        relationships: [
          {
            name: 'contains',
            direction: 'in',
            otherEnd: { fromColumn: 'Area', template: 'geometry.area.AREA_{value}' },
          },
        ],
      },
    ],
  });
  const ctx: ValidationContext = { models: [], existingTwinIds: new Set(['geometry.area.AREA_10300']) };
  const t = transformSource(spec, source, { context: ctx });
  assert.equal(t.counts.relationships, 1, 'only the resolvable area links');
  const rels = t.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships);
  assert.deepEqual(rels, [
    { $sourceId: 'geometry.area.AREA_10300', $targetId: 'p-001', $relationshipName: 'contains' },
  ]);
  const miss = t.rowResults.find((r) => r.twinId === 'p-002');
  assert.ok(
    miss?.messages.some((m) => m.includes('geometry.area.AREA_99999')),
    'unresolved template warns with the templated id',
  );
});

test('otherEnd.parentDelimiter builds a hierarchy from dotted codes (no parent column)', () => {
  const csv = ['Floc,Name', '7002,Plant', '7002.01,Facilities', '7002.01.02,Workshops'].join('\n');
  const source = parseSource({ name: 'flocs.csv', data: csv });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'flocs',
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Floc;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'Floc' },
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Floc', parentDelimiter: '.' } }],
      },
    ],
  });
  const t = transformSource(spec, source);
  const rels = t.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships);
  assert.deepEqual(
    rels.map((r: { $sourceId: string; $targetId: string }) => [r.$sourceId, r.$targetId]),
    [
      ['7002', '7002.01'],
      ['7002.01', '7002.01.02'],
    ],
    'roots get no relationship; children link to the trimmed code',
  );
  assert.equal(t.rowResults.filter((r) => r.status !== 'ok').length, 0, 'roots are not warnings');
});

test('where filters skip rows silently and validate their columns', () => {
  const csv = ['Tag,Kind', 'P-001,real', 'ID-XXX,placeholder', 'P-002,real', ',junk'].join('\n');
  const source = parseSource({ name: 'assets.csv', data: csv });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'assets',
        where: [
          { column: 'Tag', op: 'notContains', value: 'XXX' },
          { column: 'Tag', op: 'notEmpty' },
        ],
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Asset;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'Tag' },
      },
    ],
  });
  const t = transformSource(spec, source);
  assert.equal(t.counts.twins, 2);
  assert.equal(t.counts.skippedRows, 2);
  assert.equal(t.rowResults.length, 2, 'filtered rows produce no row results');

  const badCol = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'assets',
          where: [{ column: 'Nope', op: 'equals' }],
          target: {
            mode: 'proposeNew',
            draft: { '@id': 'dtmi:import:Asset;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
          },
          twinId: { from: 'Tag' },
        },
      ],
    }),
    source,
  );
  assert.ok(
    badCol.specIssues.some((i) => i.message.includes("where filter (equals) column 'Nope'")),
    'missing where column reported',
  );
  assert.ok(
    badCol.specIssues.some((i) => i.severity === 'error' && i.message.includes('requires a value')),
    'valueless binary op is an error',
  );
});

test('two entities on ONE sheet keep separate row indexes (side-table pattern)', () => {
  // A register sheet whose first rows double as an area side table: the area
  // entity (where AreaCode notEmpty) and the tag entity map the SAME sheet.
  // A shared per-sheet index clobbered the first entity's row→twin ids, so
  // pass-2 relationships attached to the wrong twins.
  const csv = ['AreaCode,AreaName,Tag,Area', '100,North,T-001,100', ',,T-002,100', ',,T-003,200'].join('\n');
  const source = parseSource({ name: 'register.csv', data: csv });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'register',
        where: [{ column: 'AreaCode', op: 'notEmpty' }],
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Area;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'AreaCode' },
        displayName: { from: 'AreaName' },
        relationships: [
          { name: 'contains', direction: 'in', otherEnd: { fromColumn: 'AreaCode', template: 'geo.AREA_{value}' } },
        ],
      },
      {
        sheet: 'register',
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Tag;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'Tag' },
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Area' } }],
      },
    ],
  });
  const ctx: ValidationContext = { models: [], existingTwinIds: new Set(['geo.AREA_100']) };
  const t = transformSource(spec, source, { context: ctx });
  assert.equal(t.counts.twins, 4, 'one area + three tags');
  const rels = t.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships);
  assert.deepEqual(
    rels.map((r: { $sourceId: string; $targetId: string }) => [r.$sourceId, r.$targetId]),
    [
      ['geo.AREA_100', '100'],
      ['100', 't-001'],
      ['100', 't-002'],
    ],
    'area links to geometry AS the area twin; tags link to the area; unresolved 200 drops',
  );
  const miss = t.rowResults.find((r) => r.twinId === 't-003');
  assert.ok(
    miss?.messages.some((m) => m.includes("'200' not found")),
    'dangling tag area warns on the TAG row',
  );
});

// ============================================================================
// P2 — derived columns, model routing, constant columns, inheritance
// ============================================================================

/** Minimal DTDL interface doc. */
function iface(dtmi: string, contents: Record<string, unknown>[] = []): Record<string, unknown> {
  return { '@id': dtmi, '@type': 'Interface', '@context': 'dtmi:dtdl:context;3', contents };
}

const CLASSIFIER_CSV = [
  'Tag,Object Type,Description',
  't-1,PUCE,Slurry pump 10100-PU-001',
  't-2,,Main air compressor',
  't-3,,AcmePlant',
].join('\n');

/** The AcmePlant classifier in miniature: SAP code table, else description keywords. */
const CLASSIFIER_COLUMNS = [
  {
    sheet: 'assets',
    name: '__system',
    from: ['Object Type', 'Description'],
    map: { PUCE: 'PumpingPiping' },
    keywordRules: [{ pattern: 'compressor|\\bair\\b', value: 'HvacAir' }],
  },
  {
    sheet: 'assets',
    name: '__area',
    from: 'Description',
    regexExtract: { pattern: '\\b(\\d{5})-[A-Z]{2,4}-\\d+' },
  },
];

test('derivedColumns: map → keywords → regexExtract across two source columns, visible to where', () => {
  const source = parseSource({ name: 'assets.csv', data: CLASSIFIER_CSV });
  const spec = MappingSpecSchema.parse({
    version: 1,
    derivedColumns: CLASSIFIER_COLUMNS,
    entities: [
      {
        sheet: 'assets',
        // derived columns are computed BEFORE where — this filter reads one
        where: [{ column: '__system', op: 'notEmpty' }],
        target: { mode: 'proposeNew', draft: iface('dtmi:import:Asset;1') },
        twinId: { from: 'Tag' },
        properties: [
          { column: '__system', property: 'system' },
          { column: '__area', property: 'areaCode' },
        ],
      },
    ],
  });

  const t = transformSource(spec, source);
  assert.equal(t.specIssues.filter((i) => i.severity === 'error').length, 0);
  const twins = t.twinChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.digitalTwins);
  assert.deepEqual(
    twins.map((w: Record<string, string>) => [w.$dtId, w.system, w.areaCode ?? '']),
    [
      ['t-1', 'PumpingPiping', '10100'], // map hit on the FIRST from-column
      ['t-2', 'HvacAir', ''], // first column empty → keywords on the second
    ],
    'unclassified t-3 filtered out by the where clause on the derived column',
  );
  assert.equal(t.counts.skippedRows, 1);

  // the caller's ParsedSource must not grow columns behind its back
  assert.deepEqual(source.sheets[0].columns, ['Tag', 'Object Type', 'Description']);
  assert.equal('__system' in source.sheets[0].rows[0], false);
});

test('derivedColumns: bad regex and unknown sheet/column are spec issues, not throws', () => {
  const source = parseSource({ name: 'assets.csv', data: CLASSIFIER_CSV });
  const spec = MappingSpecSchema.parse({
    version: 1,
    derivedColumns: [
      { sheet: 'assets', name: '__bad', from: 'Description', keywordRules: [{ pattern: '([', value: 'x' }] },
      { sheet: 'assets', name: '__missing', from: 'Nope' },
      { sheet: 'nosuch', name: '__orphan', from: 'Description' },
    ],
    entities: [
      {
        sheet: 'assets',
        target: { mode: 'proposeNew', draft: iface('dtmi:import:Asset;1') },
        twinId: { from: 'Tag' },
      },
    ],
  });
  const t = transformSource(spec, source);
  assert.ok(t.specIssues.some((i) => i.severity === 'error' && /invalid keywordRules regex/.test(i.message)));
  assert.ok(t.specIssues.some((i) => i.severity === 'warning' && /source column 'Nope' not found/.test(i.message)));
  assert.ok(
    t.specIssues.some((i) => i.severity === 'error' && /sheet 'nosuch', which is not in the source/.test(i.message)),
  );
  assert.equal(t.counts.twins, 3, 'a broken derived column does not stop the rest of the transform');
});

test('target.proposeNewByColumn routes one sheet to a model family (replaces N where-filtered entities)', () => {
  const source = parseSource({ name: 'assets.csv', data: CLASSIFIER_CSV });
  const BASE = 'dtmi:import:Floc;1';
  const PUMP = 'dtmi:import:FlocPumping;1';
  const AIR = 'dtmi:import:FlocHvac;1';
  const spec = MappingSpecSchema.parse({
    version: 1,
    derivedColumns: CLASSIFIER_COLUMNS,
    entities: [
      {
        sheet: 'assets',
        target: {
          mode: 'proposeNewByColumn',
          column: '__system',
          drafts: {
            PumpingPiping: { ...iface(PUMP), extends: BASE },
            HvacAir: { ...iface(AIR), extends: BASE },
          },
          defaultDraft: iface(BASE),
        },
        twinId: { from: 'Tag' },
        displayName: { from: 'Description' },
        properties: [{ column: '__area', property: 'areaCode' }],
        relationships: [
          // 'in' is defined on the OTHER end's model; 'out' on every routed draft
          { name: 'contains', direction: 'in', otherEnd: { fromColumn: '__area', template: 'geo.AREA_{value}' } },
          { name: 'mappedArea', direction: 'out', otherEnd: { fromColumn: '__area', template: 'geo.AREA_{value}' } },
        ],
      },
    ],
  });

  const ctx: ValidationContext = { models: [], existingTwinIds: new Set(['geo.AREA_10100']) };
  const t = transformSource(spec, source, { context: ctx });
  assert.equal(t.specIssues.filter((i) => i.severity === 'error').length, 0);

  const twins = t.twinChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.digitalTwins);
  assert.deepEqual(
    twins.map((w: { $dtId: string; $metadata: { $model: string } }) => [w.$dtId, w.$metadata.$model]),
    [
      ['t-1', PUMP],
      ['t-2', AIR],
      ['t-3', BASE],
    ],
    'per-ROW model; the unmatched row lands on defaultDraft',
  );

  // Every draft the rows landed on is emitted, and the family's mappings are
  // declared ONCE — on the base the submodels extend. Copying them onto every
  // submodel instead is what the 2026-08-26 wipe cascaded through: twin values
  // attach to the child-owned def, and a later model-only import of the
  // submodel deletes it and them.
  const models: Record<string, unknown>[] = JSON.parse(t.modelsJson!).digitalTwinsModels;
  const contentNames = (dtmi: string) =>
    ((models.find((m) => m['@id'] === dtmi)!.contents ?? []) as { '@type': string; name: string }[]).map(
      (c) => `${c['@type']}:${c.name}`,
    );
  assert.equal(models.length, 3);
  assert.deepEqual(contentNames(BASE), ['Property:displayName', 'Property:areaCode', 'Relationship:mappedArea']);
  assert.deepEqual(contentNames(PUMP), [], 'inherited from the base — never re-declared');
  assert.deepEqual(contentNames(AIR), []);
  assert.equal(t.counts.relationships, 2, 'both edges, only for t-1 (the one row with an area code)');
});

test('proposeNewByColumn without a defaultDraft makes unmatched rows row-level errors', () => {
  const source = parseSource({ name: 'assets.csv', data: CLASSIFIER_CSV });
  const spec = MappingSpecSchema.parse({
    version: 1,
    derivedColumns: CLASSIFIER_COLUMNS,
    entities: [
      {
        sheet: 'assets',
        target: {
          mode: 'proposeNewByColumn',
          column: '__system',
          drafts: { PumpingPiping: iface('dtmi:import:P;1'), HvacAir: iface('dtmi:import:H;1') },
        },
        twinId: { from: 'Tag' },
      },
    ],
  });
  const t = transformSource(spec, source);
  assert.equal(t.counts.twins, 2);
  assert.equal(t.counts.skippedRows, 1);
  const bad = t.rowResults.find((r) => r.status === 'error');
  assert.ok(bad?.messages[0].includes("no draft for routing value ''"), 'named loudly, not dropped');

  // a routing column that does not exist is a fatal spec error
  const noCol = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'assets',
          target: { mode: 'proposeNewByColumn', column: '__system', drafts: { a: iface('dtmi:import:P;1') } },
          twinId: { from: 'Tag' },
        },
      ],
    }),
    source,
  );
  assert.ok(noCol.specIssues.some((i) => i.severity === 'error' && /model routing column '__system'/.test(i.message)));
  assert.equal(noCol.counts.twins, 0);
});

test('a routed family publishes only the drafts rows landed on (blast radius)', () => {
  // `import_dtdl_graph` DELETES whatever a live model carries that the draft
  // does not, so an untouched submodel in modelsJson is a model at risk for
  // nothing. Only PumpingPiping matches here; Hvac must stay out of the chunk.
  const source = parseSource({ name: 'assets.csv', data: 'Tag,Object Type\nt-1,PUCE' });
  const BASE = 'dtmi:import:Floc;1';
  const spec = MappingSpecSchema.parse({
    version: 1,
    derivedColumns: CLASSIFIER_COLUMNS,
    entities: [
      {
        sheet: 'assets',
        target: {
          mode: 'proposeNewByColumn',
          column: '__system',
          drafts: {
            PumpingPiping: { ...iface('dtmi:import:FlocPumping;1'), extends: BASE },
            HvacAir: { ...iface('dtmi:import:FlocHvac;1'), extends: BASE },
          },
          defaultDraft: iface(BASE),
        },
        twinId: { from: 'Tag' },
      },
    ],
  });
  const t = transformSource(spec, source);
  const ids = (JSON.parse(t.modelsJson!).digitalTwinsModels as { '@id': string }[]).map((m) => m['@id']);
  assert.deepEqual(ids.sort(), [BASE, 'dtmi:import:FlocPumping;1'], 'the base rides along (extends must resolve)');
  assert.equal(t.counts.models, 2);
});

test('an entity whose every row fails is a spec ERROR, not a green model-only apply', () => {
  // Classifier drift: the routing values stopped covering the source. Every row
  // errors, zero twins — but the model chunk would still publish the family
  // and the studio's Apply gate (`report.ok`) would let it.
  const source = parseSource({ name: 'assets.csv', data: 'Tag,Object Type\nt-1,NOPE\nt-2,ALSO-NOPE' });
  const spec = MappingSpecSchema.parse({
    version: 1,
    derivedColumns: CLASSIFIER_COLUMNS,
    entities: [
      {
        sheet: 'assets',
        target: {
          mode: 'proposeNewByColumn',
          column: '__system',
          drafts: { PumpingPiping: iface('dtmi:import:P;1') },
        },
        twinId: { from: 'Tag' },
      },
    ],
  });
  const t = transformSource(spec, source);
  assert.equal(t.counts.twins, 0);
  assert.ok(
    t.specIssues.some((i) => i.severity === 'error' && /all 2 mapped row\(s\)/.test(i.message)),
    JSON.stringify(t.specIssues),
  );
  assert.equal(t.modelsJson, null, 'and no model chunk to apply destructively');
});

test('constantColumn + derivedFrom build a grouping level with no hand-built sheet', () => {
  // The fleet-root hack: one grouping twin per delivery package, all hung off
  // an existing root twin via a literal column.
  const csv = ['Asset ID,Raw Package', 'a-1,pkg 1', 'a-2,pkg 1', 'a-3,pkg 2'].join('\n');
  const source = parseSource({ name: 'fleet.csv', data: csv });
  const GROUP = iface('dtmi:import:FleetGroup;1');
  const spec = MappingSpecSchema.parse({
    version: 1,
    // derived columns land BEFORE derivedFrom materialization, so a synthetic
    // entity can fan out over a COMPUTED column's distinct values
    derivedColumns: [{ sheet: 'fleet', name: 'Package', from: 'Raw Package', map: { 'pkg 1': 'P1', 'pkg 2': 'P2' } }],
    entities: [
      {
        sheet: '__packages',
        derivedFrom: { sheet: 'fleet', column: 'Package' },
        constantColumn: { name: 'Root', value: 'underground-fleet' },
        target: { mode: 'proposeNew', draft: GROUP },
        twinId: { from: 'Package' },
        displayName: { from: 'Package' },
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Root' } }],
      },
      {
        sheet: 'fleet',
        target: { mode: 'proposeNew', draft: iface('dtmi:import:Mobile;1') },
        twinId: { from: 'Asset ID' },
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Package' } }],
      },
    ],
  });

  const ctx: ValidationContext = { models: [], existingTwinIds: new Set(['underground-fleet']) };
  const t = transformSource(spec, source, { context: ctx });
  assert.equal(t.specIssues.filter((i) => i.severity === 'error').length, 0);
  assert.equal(t.counts.twins, 5, '2 package groups + 3 assets');
  const rels = t.relationshipChunks
    .flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships)
    .map((r: { $sourceId: string; $targetId: string }) => [r.$sourceId, r.$targetId]);
  assert.deepEqual(rels, [
    ['underground-fleet', 'p1'],
    ['underground-fleet', 'p2'],
    ['p1', 'a-1'],
    ['p1', 'a-2'],
    ['p2', 'a-3'],
  ]);

  // two entities on ONE sheet cannot disagree about a constant column's value
  const clash = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'fleet',
          constantColumn: { name: 'Root', value: 'a' },
          target: { mode: 'proposeNew', draft: GROUP },
          twinId: { from: 'Asset ID' },
        },
        {
          sheet: 'fleet',
          constantColumn: { name: 'Root', value: 'b' },
          target: { mode: 'proposeNew', draft: GROUP },
          twinId: { from: 'Asset ID' },
        },
      ],
    }),
    source,
  );
  assert.ok(clash.specIssues.some((i) => i.severity === 'error' && /declared twice on sheet 'fleet'/.test(i.message)));
});

test('modelPropertyAdds is inheritance-aware: an ancestor’s property is not missing on the submodel', () => {
  // The 2026-08-26 wipe: base properties copied onto every submodel, then a
  // later model-only import of the submodel cascaded the twin VALUES away.
  const BASE = 'dtmi:import:Floc;1';
  const SUB = 'dtmi:import:FlocPumping;1';
  const csv = ['Tag,Name,flocCode,newThing', 't-1,Pump A,7002.1,x'].join('\n');
  const source = parseSource({ name: 'assets.csv', data: csv });
  const ctx: ValidationContext = {
    models: [
      {
        dtmi: BASE,
        properties: [
          { name: 'displayName', type: 'string' },
          { name: 'flocCode', type: 'string' },
        ],
        relationships: [{ name: 'contains' }],
      },
      { dtmi: SUB, properties: [], relationships: [], extends: [BASE] },
    ],
  };
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'assets',
        target: { mode: 'existing', dtmi: SUB },
        twinId: { from: 'Tag' },
        displayName: { from: 'Name' },
        properties: [{ column: 'flocCode', property: 'flocCode' }],
        relationships: [{ name: 'contains', direction: 'out', otherEnd: { fromColumn: 'flocCode' } }],
      },
    ],
  });

  const t = transformSource(spec, source, { context: ctx });
  assert.deepEqual(t.modelPropertyAdds, [], 'displayName + flocCode are INHERITED, not missing');
  assert.deepEqual(
    t.specIssues.filter((i) => i.severity === 'warning' && /not defined on model/.test(i.message)),
    [],
  );

  // ...and a property defined nowhere in the chain is still queued
  const withNew = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'assets',
          target: { mode: 'existing', dtmi: SUB },
          twinId: { from: 'Tag' },
          properties: [{ column: 'newThing', property: 'newThing' }],
        },
      ],
    }),
    source,
    { context: ctx },
  );
  assert.deepEqual(withNew.modelPropertyAdds, [{ dtmi: SUB, name: 'newThing', schema: 'string' }]);

  // extends is read off a draft too, so a canvas context built from drafts inherits
  const info = modelInfoFromDraft({ ...iface(SUB), extends: BASE });
  assert.deepEqual(info!.extends, [BASE]);
});

// ---- collect: child rows packed into one property per parent twin ---------

/** Synthetic drillhole file: 3 collars + 9 assay intervals, out of depth order. */
function drillholeSource(extraAssays: Record<string, unknown>[] = []) {
  const assay = (hole: string, from: number, au: unknown) => ({
    hole_id: hole,
    from_m: from,
    to_m: from + 1,
    au_ppm: au,
    sampled: '2026-03-01',
  });
  return {
    kind: 'xlsx',
    name: 'drillholes.xlsx',
    sheets: [
      {
        name: 'Collars',
        columns: ['hole_id', 'easting', 'northing'],
        rows: ['DH-001', 'DH-002', 'DH-003'].map((h, i) => ({ hole_id: h, easting: 1000 + i, northing: 2000 + i })),
      },
      {
        name: 'Assays',
        columns: ['hole_id', 'from_m', 'to_m', 'au_ppm', 'sampled'],
        rows: [
          assay('DH-001', 10, 0.5),
          assay('DH-002', 0, 1.1),
          assay('DH-001', 9, 0.4),
          assay('DH-003', 2, 0.2),
          assay('DH-001', 0, '<0.005'),
          assay('DH-002', 5, 1.4),
          assay('DH-003', 1, 0.1),
          assay('DH-002', 3, 1.2),
          assay('DH-003', 0, null),
          ...extraAssays,
        ],
      },
    ] as { name: string; columns: string[]; rows: Record<string, unknown>[] }[],
  };
}

const COLLAR_DRAFT = { '@id': 'dtmi:import:Collar;1', '@type': 'Interface', contents: [] };

function collarSpec(collect: Record<string, unknown> = {}, extraEntities: unknown[] = []) {
  return MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'Collars',
        target: { mode: 'proposeNew', draft: COLLAR_DRAFT },
        twinId: { from: 'hole_id' },
        properties: [{ column: 'easting', property: 'easting', coerce: { type: 'double' } }],
        collect: [
          {
            sheet: 'Assays',
            parentKey: 'hole_id',
            property: 'assays',
            fields: [
              { column: 'from_m', coerce: { type: 'double' } },
              { column: 'to_m', coerce: { type: 'double' } },
              { column: 'au_ppm', coerce: { type: 'double' } },
              { column: 'sampled', coerce: { type: 'date' } },
            ],
            orderBy: 'from_m',
            ...collect,
          },
        ],
      },
      ...extraEntities,
    ],
  });
}

function twinsOf(t: ReturnType<typeof transformSource>): Record<string, Record<string, unknown>> {
  const twins = t.twinChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.digitalTwins);
  return Object.fromEntries(twins.map((tw: Record<string, unknown>) => [tw.$dtId, tw]));
}

test('collect packs a child sheet into one ordered property per parent twin', () => {
  const t = transformSource(collarSpec(), drillholeSource());
  assert.equal(t.counts.twins, 3, 'one twin per hole, not per interval');
  assert.equal(t.counts.collectedRows, 9);
  const twins = twinsOf(t);
  const dh1 = JSON.parse(twins['dh-001'].assays as string);
  assert.deepEqual(
    dh1.map((r: { from_m: number }) => r.from_m),
    [0, 9, 10],
    'numeric order: 10 sorts after 9',
  );
  // a value that does not coerce keeps the row with a null; dates are ISO text
  assert.deepEqual(dh1[0], { from_m: 0, to_m: 1, au_ppm: null, sampled: '2026-03-01' });
  const dh3 = JSON.parse(twins['dh-003'].assays as string);
  assert.equal(dh3[0].au_ppm, null, 'an empty cell is kept as null');
  assert.equal(dh3.length, 3);
  // one aggregated coercion warning on the parent row
  const dh1Row = t.rowResults.find((r) => r.twinId === 'dh-001')!;
  assert.equal(dh1Row.status, 'warning');
  assert.match(dh1Row.messages.join(' '), /assays: au_ppm \(Assays row 5\): '<0\.005' is not a number/);
  assert.equal(t.specIssues.filter((i) => i.severity === 'error').length, 0, JSON.stringify(t.specIssues));
});

test('collect: the parent draft gains a string property that names the row shape', () => {
  const t = transformSource(collarSpec(), drillholeSource());
  const draft = JSON.parse(t.modelsJson!).digitalTwinsModels[0];
  const prop = draft.contents.find((c: { name: string }) => c.name === 'assays');
  assert.equal(prop['@type'], 'Property');
  assert.equal(prop.schema, 'string');
  assert.match(prop.description, /JSON array of rows from sheet 'Assays'.*from_m: double.*ordered by from_m/);
  // the web twin panel finds the property by this marker and reads its value as rows
  assert.ok(isCollectedRowsDescription(prop.description));
  assert.deepEqual(parseCollectedRows(twinsOf(t)['dh-001'].assays as string)?.fields, [
    'from_m',
    'to_m',
    'au_ppm',
    'sampled',
  ]);
});

test('collect onto a reused import-owned model queues a string property add', () => {
  const ctx: ValidationContext = {
    models: [{ dtmi: 'dtmi:import:Collar;1', properties: [{ name: 'easting', type: 'double' }], relationships: [] }],
  };
  const spec = collarSpec();
  spec.entities[0].target = { mode: 'existing', dtmi: 'dtmi:import:Collar;1' };
  const t = transformSource(spec, drillholeSource(), { context: ctx });
  assert.deepEqual(
    t.modelPropertyAdds?.map(({ dtmi, name, schema }) => ({ dtmi, name, schema })),
    [{ dtmi: 'dtmi:import:Collar;1', name: 'assays', schema: 'string' }],
  );
  // the add carries the row-shape note, so the twin panel shows the rows
  assert.ok(isCollectedRowsDescription(t.modelPropertyAdds?.[0].description));
});

test('collect: a draft string property without a description gets the row-shape note', () => {
  const assays = (t: ReturnType<typeof transformSource>, dtmi: string) =>
    JSON.parse(t.modelsJson!)
      .digitalTwinsModels.find((m: { '@id': string }) => m['@id'] === dtmi)
      .contents.find((c: { name: string }) => c.name === 'assays');
  // the draft defines the property itself
  const own = collarSpec();
  own.entities[0].target = {
    mode: 'proposeNew',
    draft: { ...COLLAR_DRAFT, contents: [{ '@type': 'Property', name: 'assays', schema: 'string' }] },
  };
  const t = transformSource(own, drillholeSource());
  assert.ok(isCollectedRowsDescription(assays(t, 'dtmi:import:Collar;1').description));
  // an author's own description is kept
  own.entities[0].target = {
    mode: 'proposeNew',
    draft: {
      ...COLLAR_DRAFT,
      contents: [{ '@type': 'Property', name: 'assays', schema: 'string', description: 'mine' }],
    },
  };
  assert.equal(assays(transformSource(own, drillholeSource()), 'dtmi:import:Collar;1').description, 'mine');
});

test('collect: a name the draft or model defines as non-string is a spec error', () => {
  const wrong = /collect 'assays': the model defines 'assays' as (Array|double); a collected property must be a string/;
  // a proposeNew draft that already defines the property as Array<Object>
  const spec = collarSpec();
  spec.entities[0].target = {
    mode: 'proposeNew',
    draft: {
      ...COLLAR_DRAFT,
      contents: [
        {
          '@type': 'Property',
          name: 'assays',
          schema: { '@type': 'Array', elementSchema: { '@type': 'Object', fields: [] } },
        },
      ],
    },
  };
  const t = transformSource(spec, drillholeSource());
  assert.ok(
    t.specIssues.some((i) => i.severity === 'error' && wrong.test(i.message)),
    JSON.stringify(t.specIssues),
  );
  // an existing model with the name as a double
  const ctx: ValidationContext = {
    models: [{ dtmi: 'dtmi:import:Collar;1', properties: [{ name: 'assays', type: 'double' }], relationships: [] }],
  };
  const onModel = collarSpec();
  onModel.entities[0].target = { mode: 'existing', dtmi: 'dtmi:import:Collar;1' };
  const t2 = transformSource(onModel, drillholeSource(), { context: ctx });
  assert.ok(
    t2.specIssues.some((i) => i.severity === 'error' && wrong.test(i.message)),
    JSON.stringify(t2.specIssues),
  );
  // a string definition is fine
  ctx.models[0].properties[0].type = 'string';
  const t3 = transformSource(onModel, drillholeSource(), { context: ctx });
  assert.equal(t3.specIssues.filter((i) => i.severity === 'error').length, 0, JSON.stringify(t3.specIssues));
});

test('collect: orphan child rows are warning rows; all orphaned is a spec error', () => {
  const t = transformSource(collarSpec(), drillholeSource([{ hole_id: 'DH-999', from_m: 0, to_m: 1 }]));
  const orphan = t.rowResults.find((r) => r.sheet === 'Assays')!;
  assert.equal(orphan.status, 'warning');
  assert.equal(orphan.rowIndex, 9);
  assert.match(orphan.messages[0], /no parent row in 'Collars' with hole_id='DH-999'/);
  assert.equal(t.counts.twins, 3);
  assert.equal(validateMapping(collarSpec(), drillholeSource()).ok, true);

  const allOrphaned = collarSpec({ parentKey: 'sampled' });
  assert.equal(validateMapping(allOrphaned, drillholeSource()).ok, false);
  const none = transformSource(allOrphaned, drillholeSource());
  assert.ok(
    none.specIssues.some((i) => i.severity === 'error' && /none of the 9 row\(s\) of sheet 'Assays'/.test(i.message)),
    JSON.stringify(none.specIssues),
  );
});

test('collect: a parent over the per-twin limit is a row error, never truncated', () => {
  const many = Array.from({ length: 500 }, (_, i) => ({ hole_id: 'DH-002', from_m: 100 + i, to_m: 101 + i }));
  const spec = collarSpec();
  spec.options.chunkBytes = 10_000;
  const t = transformSource(spec, drillholeSource(many));
  const dh2 = t.rowResults.find((r) => r.twinId === 'dh-002')!;
  assert.equal(dh2.status, 'error');
  assert.match(dh2.messages[0], /collected 503 rows = .* MB, over the per-twin limit/);
  assert.deepEqual(Object.keys(twinsOf(t)).sort(), ['dh-001', 'dh-003'], 'the other holes import');
  assert.equal(t.counts.collectedRows, 6);
});

test('collect from the sheet a derivedFrom parent was derived from', () => {
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'Holes',
        derivedFrom: { sheet: 'Assays', column: 'hole_id' },
        target: { mode: 'proposeNew', draft: COLLAR_DRAFT },
        twinId: { from: 'hole_id' },
        collect: [
          { sheet: 'Assays', parentKey: 'hole_id', property: 'assays', fields: [{ column: 'from_m', name: 'from' }] },
        ],
      },
    ],
  });
  const twins = twinsOf(transformSource(spec, drillholeSource()));
  assert.deepEqual(Object.keys(twins).sort(), ['dh-001', 'dh-002', 'dh-003']);
  // no orderBy: source row order
  assert.deepEqual(JSON.parse(twins['dh-001'].assays as string), [{ from: 10 }, { from: 9 }, { from: 0 }]);
});

test('collect guards: a collected sheet keyed on parentKey as twins, and a twin that contains itself', () => {
  const surveyEntity = {
    sheet: 'Assays',
    target: { mode: 'proposeNew', draft: { '@id': 'dtmi:import:Survey;1', '@type': 'Interface' } },
    twinId: { from: 'hole_id' },
    relationships: [
      {
        name: 'contains',
        direction: 'in',
        otherEnd: { fromColumn: 'hole_id', crossSheet: { sheet: 'Collars', keyColumn: 'hole_id' } },
      },
    ],
  };
  const t = transformSource(collarSpec({}, [surveyEntity]), drillholeSource());
  assert.ok(
    t.specIssues.some(
      (i) => i.severity === 'error' && /sheet 'Assays' has several rows per hole_id; it is collected/.test(i.message),
    ),
    JSON.stringify(t.specIssues),
  );

  // Without the collect, the same entity is the self-contains case: skipped with a warning.
  const plain = MappingSpecSchema.parse({
    version: 1,
    entities: [{ ...collarSpec().entities[0], collect: [] }, surveyEntity],
  });
  const p = transformSource(plain, drillholeSource());
  assert.equal(p.counts.relationships, 0);
  assert.match(p.rowResults.find((r) => r.sheet === 'Assays')!.messages.join(' '), /dh-001' would link to itself/);
});

test('consider-collect warning when a contains child has far more twins than its parent', () => {
  const source = drillholeSource();
  source.sheets.push({
    name: 'Samples',
    columns: ['id', 'hole_id'],
    rows: Array.from({ length: 33 }, (_, i) => ({ id: `S-${i}`, hole_id: `DH-00${(i % 3) + 1}` })),
  });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      { ...collarSpec().entities[0], collect: [] },
      {
        sheet: 'Samples',
        target: { mode: 'proposeNew', draft: { '@id': 'dtmi:import:Sample;1', '@type': 'Interface' } },
        twinId: { from: 'id' },
        relationships: [
          {
            name: 'contains',
            direction: 'in',
            otherEnd: { fromColumn: 'hole_id', crossSheet: { sheet: 'Collars', keyColumn: 'hole_id' } },
          },
        ],
      },
    ],
  });
  const t = transformSource(spec, source);
  assert.ok(
    t.specIssues.some((i) => i.severity === 'warning' && /consider a collect on 'Collars'/.test(i.message)),
    JSON.stringify(t.specIssues),
  );
});

test('collect: spec round-trip defaults to [] and the JSON Schema carries it', async () => {
  assert.deepEqual(MappingSpecSchema.parse(pumpSpec()).entities[0].collect, []);
  const { z } = await import('zod');
  assert.match(JSON.stringify(z.toJSONSchema(MappingSpecSchema)), /"collect"/);
  const t = transformSource(collarSpec({ fields: [{ column: 'nope' }] }), drillholeSource());
  assert.ok(t.specIssues.some((i) => i.severity === 'error' && /'nope' not found in sheet 'Assays'/.test(i.message)));
});

// ---- $turboTwin: a row only states a position its cells hold ----
function geoTwins(rows: Record<string, unknown>[], mapping: Partial<MappingSpecInput['entities'][number]>) {
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [{ sheet: 'S', target: { mode: 'existing', dtmi: 'dtmi:t:T;1' }, twinId: { from: 'id' }, ...mapping }],
  });
  const t = transformSource(
    spec,
    { kind: 'json', name: 'geo.json', sheets: [{ name: 'S', columns: Object.keys(rows[0]), rows }] },
    { context: { models: [{ dtmi: 'dtmi:t:T;1', properties: [], relationships: [] }] } },
  );
  const twins = t.twinChunks.flatMap(
    (c) =>
      (JSON.parse(c) as { digitalTwinsGraph: { digitalTwins: Record<string, unknown>[] } }).digitalTwinsGraph
        .digitalTwins,
  );
  return { block: twins[0].$turboTwin as Record<string, unknown> | undefined, messages: t.rowResults[0].messages };
}
const GEO = { latFrom: 'lat', lonFrom: 'lon' };

test('a blank lat or lon states no position, so a re-import keeps the one the twin has', () => {
  for (const blank of ['', '  ', null, undefined]) {
    assert.equal(geoTwins([{ id: 'a', lat: blank, lon: blank }], { geo: GEO }).block, undefined);
    const half = geoTwins([{ id: 'a', lat: blank, lon: 18 }], { geo: GEO });
    assert.equal(half.block, undefined);
    assert.match(half.messages.join(), /invalid geo coordinates/);
  }
  // a real zero is a position
  assert.deepEqual(geoTwins([{ id: 'a', lat: 0, lon: '0' }], { geo: GEO }).block?.location, {
    latitude: 0,
    longitude: 0,
  });
});

test('a blank elevation states no elevation', () => {
  const { block } = geoTwins([{ id: 'a', lat: 1, lon: 2, z: '' }], { geo: { ...GEO, elevationFrom: 'z' } });
  assert.deepEqual(block?.location, { latitude: 1, longitude: 2 });
});

test('a visual asset with no position says nothing about location', () => {
  const { block } = geoTwins([{ id: 'a', path: '/Game/A' }], { visualAsset: { assetPathFrom: { column: 'path' } } });
  assert.deepEqual(block, { visualAsset: { assetPath: '/Game/A' } });
});

// ---- Merge: what a re-sent draft or a moved twin would lose ------------------

const HOLE_DTMI = 'dtmi:import:DrillHole;1';
const holeDraft = (names: string[], id = HOLE_DTMI) => ({
  '@id': id,
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Drill hole',
  contents: names.map((name) => ({ '@type': 'Property', name, schema: 'string' })) as Record<string, unknown>[],
});
const liveHole: ModelInfo = {
  dtmi: HOLE_DTMI,
  properties: [{ name: 'depth', type: 'string' }],
  relationships: [{ name: 'partOf' }],
};
const surveyCsv = parseSource({ name: 'survey.csv', data: 'hole_id,azimuth\nDH-1,90\nDH-2,45\n' });
const surveySpec = (conflictMode: string, target: unknown = { mode: 'proposeNew', draft: holeDraft(['azimuth']) }) =>
  MappingSpecSchema.parse({
    version: 1,
    options: { conflictMode },
    entities: [
      {
        sheet: 'survey',
        target,
        twinId: { from: 'hole_id' },
        properties: [{ column: 'azimuth', property: 'azimuth', coerce: { type: 'string' } }],
      },
    ],
  });
const issuesMatching = (t: { specIssues: SpecIssue[] }, re: RegExp) => t.specIssues.filter((i) => re.test(i.message));

test('Merge: a live import-owned draft that lacks live content is never sent, its new column is added', () => {
  const t = transformSource(surveySpec('MergeExisting'), surveyCsv, { context: { models: [liveHole] } });
  assert.equal(t.modelsJson, null, 'the model chunk would delete depth and its values');
  assert.equal(t.counts.models, 0);
  assert.deepEqual(t.modelPropertyAdds, [{ dtmi: HOLE_DTMI, name: 'azimuth', schema: 'string' }]);
  assert.equal(t.rowResults[0].dtmi, HOLE_DTMI);
  assert.deepEqual(
    t.specIssues.filter((i) => i.severity === 'error'),
    [],
  );
});

test('Merge: a draft that restates all live content still refreshes the model', () => {
  const draft = holeDraft(['depth', 'azimuth']);
  draft.contents.push({ '@type': 'Relationship', name: 'partOf' });
  const t = transformSource(surveySpec('MergeExisting', { mode: 'proposeNew', draft }), surveyCsv, {
    context: { models: [liveHole] },
  });
  assert.equal(t.counts.models, 1);
  assert.deepEqual(t.modelPropertyAdds, []);
});

test('Merge: a draft with a new id, or no project context, is sent as before', () => {
  const draft = holeDraft(['azimuth'], 'dtmi:import:New;1');
  const fresh = transformSource(surveySpec('MergeExisting', { mode: 'proposeNew', draft }), surveyCsv, {
    context: { models: [liveHole] },
  });
  assert.equal(fresh.counts.models, 1);
  assert.equal(transformSource(surveySpec('MergeExisting'), surveyCsv).counts.models, 1);
});

test('Merge: a telemetry or component the draft omits counts as live content', () => {
  const live: ModelInfo = { dtmi: HOLE_DTMI, properties: [], relationships: [], otherContent: ['rate'] };
  const t = transformSource(surveySpec('MergeExisting'), surveyCsv, { context: { models: [live] } });
  assert.equal(t.modelsJson, null);
});

test('Merge: content the live model already inherits is not lacking, so the draft is still sent', () => {
  const base: ModelInfo = { dtmi: 'dtmi:import:Base;1', properties: [{ name: 'depth' }], relationships: [] };
  const live: ModelInfo = { dtmi: HOLE_DTMI, properties: [{ name: 'depth' }], relationships: [], extends: [base.dtmi] };
  const draft = { ...holeDraft(['azimuth']), extends: base.dtmi };
  const t = transformSource(surveySpec('MergeExisting', { mode: 'proposeNew', draft }), surveyCsv, {
    context: { models: [base, live] },
  });
  assert.equal(t.counts.models, 1);
});

test('Merge: an `extends` the draft newly brings does not protect the live definition', () => {
  // The core reads the chain as it stood before the payload, so it would delete depth and its values.
  const base: ModelInfo = { dtmi: 'dtmi:import:Base;1', properties: [{ name: 'depth' }], relationships: [] };
  const draft = { ...holeDraft(['azimuth']), extends: base.dtmi };
  const t = transformSource(surveySpec('MergeExisting', { mode: 'proposeNew', draft }), surveyCsv, {
    context: { models: [base, { ...liveHole, relationships: [] }] },
  });
  assert.equal(t.modelsJson, null);
  assert.equal(t.rowResults[0].dtmi, HOLE_DTMI);
});

test('Merge: an `extends` the draft drops does not protect the live definition', () => {
  const base: ModelInfo = { dtmi: 'dtmi:import:Base;1', properties: [{ name: 'depth' }], relationships: [] };
  const live: ModelInfo = { ...liveHole, relationships: [], extends: [base.dtmi] };
  const t = transformSource(surveySpec('MergeExisting'), surveyCsv, { context: { models: [base, live] } });
  assert.equal(t.modelsJson, null);
});

test('Merge: a relationship property the draft omits counts as live content', () => {
  const live: ModelInfo = {
    dtmi: HOLE_DTMI,
    properties: [],
    relationships: [{ name: 'contains' }],
    otherContent: ['contains.weight'],
  };
  const restated = holeDraft(['azimuth']);
  restated.contents.push({ '@type': 'Relationship', name: 'contains' });
  const flipped = transformSource(surveySpec('MergeExisting', { mode: 'proposeNew', draft: restated }), surveyCsv, {
    context: { models: [live] },
  });
  assert.equal(flipped.modelsJson, null, 'the core would delete weight and its values on every link');

  const whole = holeDraft(['azimuth']);
  whole.contents.push({
    '@type': 'Relationship',
    name: 'contains',
    properties: [{ name: 'weight', schema: 'double' }],
  });
  const sent = transformSource(surveySpec('MergeExisting', { mode: 'proposeNew', draft: whole }), surveyCsv, {
    context: { models: [live] },
  });
  assert.equal(sent.counts.models, 1);
});

test('Merge refuses a draft it cannot keep: a model no import owns, and a routed family', () => {
  const foreign: ModelInfo = { ...liveHole, dtmi: 'dtmi:acme:Hole;1' };
  const t = transformSource(
    surveySpec('MergeExisting', { mode: 'proposeNew', draft: holeDraft(['azimuth'], foreign.dtmi) }),
    surveyCsv,
    { context: { models: [foreign] } },
  );
  const lost = t.specIssues.filter((i) => i.severity === 'error');
  assert.equal(lost.length, 1);
  assert.match(lost[0].message, /depth/);
  assert.match(lost[0].message, /partOf/);
  assert.equal(t.specIssues[0], lost[0], 'first, so the strip never folds it');
  assert.equal(reportFromTransform(t).ok, false);

  const routed = {
    mode: 'proposeNewByColumn',
    column: 'hole_id',
    drafts: { 'DH-1': holeDraft(['azimuth']), 'DH-2': holeDraft(['azimuth'], 'dtmi:import:Other;1') },
  };
  const r = transformSource(surveySpec('MergeExisting', routed), surveyCsv, { context: { models: [liveHole] } });
  assert.equal(r.specIssues.filter((i) => i.severity === 'error').length, 1);

  // Replace keeps its rule: the model is replaced, and the dialog says so.
  const replace = transformSource(surveySpec('UpdateExisting', routed), surveyCsv, { context: { models: [liveHole] } });
  assert.deepEqual(
    replace.specIssues.filter((i) => i.severity === 'error'),
    [],
  );
});

test('Merge does not refuse a draft that loses nothing once it is sent', () => {
  // The mapped column puts `depth` on the draft, so the model chunk keeps it.
  const foreign: ModelInfo = { ...liveHole, dtmi: 'dtmi:acme:Hole;1', relationships: [] };
  const source = parseSource({ name: 'survey.csv', data: 'hole_id,depth\nDH-1,90\n' });
  const spec = MappingSpecSchema.parse({
    version: 1,
    options: { conflictMode: 'MergeExisting' },
    entities: [
      {
        sheet: 'survey',
        target: { mode: 'proposeNew', draft: holeDraft([], foreign.dtmi) },
        twinId: { from: 'hole_id' },
        properties: [{ column: 'depth', property: 'depth', coerce: { type: 'string' } }],
      },
    ],
  });
  const t = transformSource(spec, source, { context: { models: [foreign] } });
  assert.equal(t.counts.models, 1);
  assert.deepEqual(
    t.specIssues.filter((i) => i.severity === 'error'),
    [],
  );

  // A routed draft no row lands on is not sent, so it loses nothing either.
  const routed = {
    mode: 'proposeNewByColumn',
    column: 'hole_id',
    drafts: { 'DH-1': holeDraft(['azimuth'], 'dtmi:import:Fresh;1'), 'DH-9': holeDraft(['azimuth']) },
  };
  const r = transformSource(
    surveySpec('MergeExisting', routed),
    parseSource({ name: 'survey.csv', data: 'hole_id,azimuth\nDH-1,90\n' }),
    {
      context: { models: [liveHole] },
    },
  );
  assert.deepEqual(
    r.specIssues.filter((i) => i.severity === 'error'),
    [],
  );
});

// ---- Merge: the core drops a value its live column cannot take, with only a log line

const depthSource = (depth: string) => parseSource({ name: 'survey.csv', data: `hole_id,depth\nDH-1,${depth}\n` });
const depthSpec = (
  coerce: string,
  target: unknown = { mode: 'proposeNew', draft: holeDraft(['azimuth']) },
  mode = 'MergeExisting',
) =>
  MappingSpecSchema.parse({
    version: 1,
    options: { conflictMode: mode },
    entities: [
      {
        sheet: 'survey',
        target,
        twinId: { from: 'hole_id' },
        properties: [{ column: 'depth', property: 'depth', coerce: { type: coerce } }],
      },
    ],
  });
const liveDepth = (type: string): ModelInfo => ({
  dtmi: HOLE_DTMI,
  properties: [
    { name: 'depth', type },
    { name: 'rig', type: 'string' },
  ],
  relationships: [],
});

test('Merge: a number mapped onto a live string column goes as text, and the column is named', () => {
  const t = transformSource(depthSpec('double'), depthSource('50'), { context: { models: [liveDepth('string')] } });
  assert.equal(t.modelsJson, null);
  assert.equal(twinsOf(t)['dh-1'].depth, '50', 'the core drops a JSON number on a string column');
  const named = issuesMatching(t, /Column 'depth'/);
  assert.equal(named.length, 1);
  assert.match(named[0].message, /double/);
  assert.match(named[0].message, /string/);
});

test('Merge: text mapped onto a live number column is read as a number, and a bad cell shows on its row', () => {
  const live = { context: { models: [liveDepth('double')] } };
  const ok = transformSource(depthSpec('string'), depthSource('12'), live);
  assert.equal(twinsOf(ok)['dh-1'].depth, 12);

  const bad = transformSource(depthSpec('string'), depthSource('12 m'), live);
  assert.equal(twinsOf(bad)['dh-1'].depth, undefined);
  assert.equal(bad.counts.properties, 0, 'a value the core would drop is not counted as imported');
  assert.match(bad.rowResults[0].messages.join(), /'12 m' is not a number/);
});

test('Merge: a live dateTime column gets the micros the core reads', () => {
  const t = transformSource(depthSpec('string'), depthSource('2026-01-01T00:00:00Z'), {
    context: { models: [liveDepth('dateTime')] },
  });
  assert.equal(twinsOf(t)['dh-1'].depth, Date.UTC(2026, 0, 1) * 1000);
});

test('Merge: a column whose live schema no cell can fill is not imported, and says so', () => {
  const t = transformSource(depthSpec('string'), depthSource('12'), { context: { models: [liveDepth('object')] } });
  assert.equal(twinsOf(t)['dh-1'].depth, undefined);
  assert.equal(t.counts.properties, 0);
  assert.match(issuesMatching(t, /Column 'depth'/)[0].message, /object/);
});

test('Merge: a mapping that matches the live column, and a target already on the model, read the same way', () => {
  const same = transformSource(depthSpec('double'), depthSource('50'), { context: { models: [liveDepth('double')] } });
  assert.equal(twinsOf(same)['dh-1'].depth, 50);
  assert.deepEqual(issuesMatching(same, /Column 'depth'/), []);

  const existing = transformSource(depthSpec('double', { mode: 'existing', dtmi: HOLE_DTMI }), depthSource('50'), {
    context: { models: [liveDepth('string')] },
  });
  assert.equal(twinsOf(existing)['dh-1'].depth, '50');
});

test('Replace still writes the mapped type', () => {
  const t = transformSource(
    depthSpec('double', { mode: 'existing', dtmi: HOLE_DTMI }, 'UpdateExisting'),
    depthSource('50'),
    { context: { models: [liveDepth('string')] } },
  );
  assert.equal(twinsOf(t)['dh-1'].depth, 50);
  assert.deepEqual(t.specIssues, []);
});

const parentSpec = (conflictMode: string) =>
  MappingSpecSchema.parse({
    version: 1,
    options: { conflictMode },
    entities: [
      {
        sheet: 'hole_id (parents)',
        derivedFrom: { sheet: 'survey', column: 'hole_id' },
        target: { mode: 'proposeNew', draft: holeDraft([], 'dtmi:import:HoleId;1') },
        twinId: { from: 'hole_id', transform: 'slugify' },
        displayName: { from: 'hole_id' },
      },
    ],
  });
const parentCtx = (ids: [string, string][]): ValidationContext => ({
  models: [liveHole],
  existingTwinIds: new Set(ids.map(([id]) => id)),
  existingTwinModels: new Map(ids),
});

test('Merge: a derived parent whose ids mostly exist on one model stays on that model', () => {
  const t = transformSource(parentSpec('MergeExisting'), surveyCsv, {
    context: parentCtx([
      ['dh-1', HOLE_DTMI],
      ['dh-2', HOLE_DTMI],
    ]),
  });
  assert.equal(t.modelsJson, null);
  assert.deepEqual(JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins, [
    { $dtId: 'dh-1', $metadata: { $model: HOLE_DTMI } },
    { $dtId: 'dh-2', $metadata: { $model: HOLE_DTMI } },
  ]);
  assert.deepEqual(t.modelPropertyAdds, [], 'no displayName forced onto the model');
  assert.equal(issuesMatching(t, /2 of 2 parent twins/).length, 1);
  assert.equal(issuesMatching(t, /moves? from model/).length, 0);
});

test('Merge: a retargeted parent keeps its name mapping for the ids it creates', () => {
  const source = parseSource({
    name: 'survey.csv',
    data: 'hole_id,azimuth\nDH-1,90\nDH-2,45\nDH-3,10\nDH-4,11\n',
  });
  const t = transformSource(parentSpec('MergeExisting'), source, {
    context: parentCtx([
      ['dh-1', HOLE_DTMI],
      ['dh-2', HOLE_DTMI],
      ['dh-3', HOLE_DTMI],
    ]),
  });
  assert.equal(t.modelsJson, null);
  assert.equal(twinsOf(t)['dh-4'].displayName, 'DH-4', 'a new parent is named like on a first import');
  assert.equal(twinsOf(t)['dh-1'].displayName, undefined, 'an existing parent keeps the name it has');
  assert.deepEqual(t.modelPropertyAdds, [{ dtmi: HOLE_DTMI, name: 'displayName', schema: 'string' }]);
});

test('Merge: a derived parent with one id in two does not retarget, and the lossy move is refused', () => {
  const t = transformSource(parentSpec('MergeExisting'), surveyCsv, { context: parentCtx([['dh-1', HOLE_DTMI]]) });
  assert.equal(t.counts.models, 1);
  const moves = issuesMatching(t, /moves? from model/);
  assert.equal(moves.length, 1);
  assert.equal(moves[0].severity, 'error');
  assert.match(moves[0].message, /depth/);
});

/** Twins an earlier file put on `collar` (a list included), and this file's new DrillHole model. */
const collarModel = (dtmi = 'dtmi:import:Collar;1'): ModelInfo => ({
  dtmi,
  properties: [{ name: 'easting' }, { name: 'surveys' }, { name: 'azimuth' }],
  relationships: [],
});
const onModels = (models: ModelInfo[], ids: [string, string][]): ValidationContext => ({
  models,
  existingTwinIds: new Set(ids.map(([id]) => id)),
  existingTwinModels: new Map(ids),
});

test('Merge: a new model whose ids all live on one import-owned model lands on that model', () => {
  const collar: ModelInfo = { ...collarModel(), properties: [{ name: 'easting' }, { name: 'surveys' }] };
  const t = transformSource(surveySpec('MergeExisting'), surveyCsv, {
    context: onModels(
      [collar],
      [
        ['dh-1', collar.dtmi],
        ['dh-2', collar.dtmi],
      ],
    ),
  });
  assert.equal(t.modelsJson, null, 'the DrillHole draft is not created');
  assert.deepEqual(
    JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins.map((r: any) => r.$metadata.$model),
    [collar.dtmi, collar.dtmi],
  );
  assert.deepEqual(t.modelPropertyAdds, [{ dtmi: collar.dtmi, name: 'azimuth', schema: 'string' }]);
  assert.equal(issuesMatching(t, /moves? from model/).length, 0, 'no twin changes model');
  assert.equal(
    issuesMatching(t, /2 of 2 twins of sheet 'survey' already exist on model 'dtmi:import:Collar;1'/).length,
    1,
  );
  assert.deepEqual(
    t.specIssues.filter((i) => i.severity === 'error'),
    [],
  );
});

test('Merge: a new model that keeps every property of an import-owned model is a move, not a retarget', () => {
  const collar = collarModel();
  const ctx = onModels(
    [collar],
    [
      ['dh-1', collar.dtmi],
      ['dh-2', collar.dtmi],
    ],
  );
  const extending = { ...holeDraft(['azimuth']), extends: collar.dtmi };
  const allOwn = holeDraft(['easting', 'surveys', 'azimuth']);
  for (const draft of [extending, allOwn]) {
    const t = transformSource(surveySpec('MergeExisting', { mode: 'proposeNew', draft }), surveyCsv, { context: ctx });
    assert.equal(JSON.parse(t.modelsJson!).digitalTwinsModels[0]['@id'], HOLE_DTMI, 'the DrillHole draft is created');
    assert.deepEqual(
      JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins.map((r: any) => r.$metadata.$model),
      [HOLE_DTMI, HOLE_DTMI],
    );
    assert.equal(issuesMatching(t, /is not created/).length, 0);
    assert.deepEqual(
      issuesMatching(t, /moves? from model/).map((i) => [i.severity, i.message]),
      [['warning', `2 twins move from model '${collar.dtmi}' to '${HOLE_DTMI}'. They keep their properties.`]],
    );
  }
});

test('Merge: a new model whose relationship the import-owned model lacks is not retargeted, the move is refused', () => {
  const collar = collarModel();
  const source = parseSource({ name: 'survey.csv', data: 'hole_id,azimuth,pad\nDH-1,90,P1\nDH-2,45,P1\n' });
  const spec = surveySpec('MergeExisting');
  spec.entities[0].relationships = [
    { name: 'locatedAt', direction: 'out', otherEnd: { fromColumn: 'pad' }, provenance: 'human' },
  ];
  const t = transformSource(spec, source, {
    context: onModels(
      [collar],
      [
        ['dh-1', collar.dtmi],
        ['dh-2', collar.dtmi],
      ],
    ),
  });
  assert.equal(issuesMatching(t, /is not created/).length, 0, 'the relationship lives only on the draft');
  assert.equal(t.specIssues[0].severity, 'error');
  assert.match(t.specIssues[0].message, /^Merge would remove 'easting', 'surveys' and their values from 2 twins/);
  assert.equal(reportFromTransform(t).ok, false);
});

test('Merge refuses a move that drops values: ids split across models, or a model no import owns', () => {
  const collar = collarModel();
  const other: ModelInfo = { dtmi: 'dtmi:import:Other;1', properties: [{ name: 'rig' }], relationships: [] };
  const split = transformSource(surveySpec('MergeExisting'), surveyCsv, {
    context: onModels(
      [collar, other],
      [
        ['dh-1', collar.dtmi],
        ['dh-2', other.dtmi],
      ],
    ),
  });
  const errors = split.specIssues.filter((i) => i.severity === 'error');
  assert.equal(errors.length, 2, 'one per model the twins leave');
  assert.equal(split.specIssues[0], errors[0], 'first, so the strip never folds it');
  assert.match(
    errors.map((e) => e.message).join('\n'),
    /^Merge would remove 'easting', 'surveys' and their values from 1 twin: it moves from model 'dtmi:import:Collar;1' to 'dtmi:import:DrillHole;1'/m,
  );
  assert.match(errors.map((e) => e.message).join('\n'), /'rig'.*choose Replace/);
  assert.equal(reportFromTransform(split).ok, false);

  const foreign = collarModel('dtmi:acme:Collar;1');
  const t = transformSource(surveySpec('MergeExisting'), surveyCsv, {
    context: onModels(
      [foreign],
      [
        ['dh-1', foreign.dtmi],
        ['dh-2', foreign.dtmi],
      ],
    ),
  });
  assert.equal(t.specIssues[0].severity, 'error');
  assert.match(t.specIssues[0].message, /^Merge would remove 'easting', 'surveys' and their values from 2 twins/);
  assert.doesNotMatch(t.specIssues[0].message, /azimuth/, 'the new model defines it, so it keeps its value');

  // A move that keeps every property is only a warning.
  const kept = transformSource(surveySpec('MergeExisting'), surveyCsv, {
    context: onModels(
      [{ ...foreign, properties: [{ name: 'azimuth' }] }],
      [
        ['dh-1', foreign.dtmi],
        ['dh-2', foreign.dtmi],
      ],
    ),
  });
  assert.deepEqual(
    kept.specIssues.map((i) => i.severity),
    ['warning'],
  );
});

test('UpdateExisting ignores every Merge rule: same chunks, same models, no extra warning', () => {
  const models = [liveHole, collarModel()];
  const full = {
    models,
    existingTwinModels: new Map([
      ['dh-1', 'dtmi:import:Collar;1'],
      ['dh-2', 'dtmi:import:Collar;1'],
    ]),
  };
  for (const spec of [surveySpec('UpdateExisting'), parentSpec('UpdateExisting')]) {
    assert.deepEqual(
      transformSource(spec, surveyCsv, { context: full }),
      transformSource(spec, surveyCsv, { context: { models } }),
    );
  }
  const t = transformSource(surveySpec('UpdateExisting'), surveyCsv, { context: full });
  assert.deepEqual(JSON.parse(t.modelsJson!).digitalTwinsModels[0].contents, [
    { '@type': 'Property', name: 'azimuth', schema: 'string' },
  ]);
  assert.deepEqual(t.modelPropertyAdds, []);
  assert.deepEqual(t.specIssues, []);
  const parent = JSON.parse(transformSource(parentSpec('UpdateExisting'), surveyCsv, { context: full }).twinChunks[0]);
  assert.equal(parent.digitalTwinsGraph.digitalTwins[0].$metadata.$model, 'dtmi:import:HoleId;1');
  assert.equal(parent.digitalTwinsGraph.digitalTwins[0].displayName, 'DH-1');
});

test('a repeated twin id counts once, warns once, and the created list holds each id once', () => {
  const source = parseSource({
    name: 'survey.csv',
    data: 'hole_id,azimuth\nDH-1,90\nDH-1,91\nDH-1,92\nDH-2,45\n',
  });
  const t = transformSource(surveySpec('UpdateExisting'), source, {
    context: { models: [liveHole], existingTwinIds: new Set(['dh-2']) },
  });
  assert.equal(t.counts.twins, 2);
  assert.equal(t.counts.creates, 1);
  assert.equal(t.counts.overwrites, 1);
  assert.equal(JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins.length, 4, 'every row is still written');
  const repeats = issuesMatching(t, /repeat a twin id/);
  assert.equal(repeats.length, 1);
  assert.match(repeats[0].message, /^2 rows repeat a twin id/);
  assert.deepEqual(createdTwinIds(t.rowResults), ['dh-1']);
  assert.ok(!t.rowResults.some((r) => r.messages.some((m) => /upsert/.test(m))));
});

test('createdTwinIds lists only ids that are there after the apply', () => {
  const rows = [
    { twinId: 'a', action: 'create' },
    { twinId: 'b', action: 'create' },
    { twinId: 'c', action: 'overwrite' },
    { twinId: 'a', action: 'create' },
  ] as Parameters<typeof createdTwinIds>[0];
  assert.deepEqual(
    createdTwinIds(rows, (id) => id !== 'b'),
    ['a'],
  );
});

test('modelIds names the models the import sends, so a promoted draft is not listed as new', () => {
  const pump = holeDraft(['flow'], 'dtmi:import:Pump;1');
  const source = parseSource({
    name: 'two.json',
    data: JSON.stringify({ survey: [{ hole_id: 'DH-1', azimuth: 1 }], pumps: [{ tag: 'P-1', flow: 2 }] }),
  });
  const spec = MappingSpecSchema.parse({
    version: 1,
    options: { conflictMode: 'MergeExisting' },
    entities: [
      {
        sheet: 'survey',
        target: { mode: 'proposeNew', draft: holeDraft(['azimuth']) },
        twinId: { from: 'hole_id' },
      },
      { sheet: 'pumps', target: { mode: 'proposeNew', draft: pump }, twinId: { from: 'tag' } },
    ],
  });
  const report = validateMapping(spec, source, { models: [liveHole] });
  assert.equal(report.counts.models, 1);
  assert.deepEqual(report.modelIds, ['dtmi:import:Pump;1']);
});

test('modelInfosFromTables reads what a re-sent model would lose, and the chain the core protects', () => {
  const table = <T>(rows: T[]) => ({ iter: () => rows });
  const prop = (name: string, parentDtmi: string, parentRelationshipId?: bigint) => ({
    name,
    parentDtmi,
    parentRelationshipId,
    schema: { tag: 'Primitive', value: { tag: 'Double' } },
  });
  const [base, hole] = ['dtmi:import:Base;1', HOLE_DTMI];
  const infos = modelInfosFromTables({
    dtdl_interface: table([{ dtmi: base }, { dtmi: hole }]),
    dtdl_property: table([prop('depth', base), prop('rig', hole), prop('weight', hole, 7n)]),
    dtdl_relationship: table([{ id: 7n, name: 'contains', parentDtmi: hole }]),
    dtdl_inheritance_chain: table([{ childDtmi: hole, ancestorDtmi: base }]),
    dtdl_telemetry: table([{ name: 'rate', parentDtmi: hole }]),
    dtdl_component: table([{ name: 'bit', parentDtmi: hole }]),
  });
  assert.deepEqual(infos[1], {
    dtmi: hole,
    properties: [
      { name: 'depth', type: 'double' },
      { name: 'rig', type: 'double' },
    ],
    relationships: [{ name: 'contains', targetDtmi: undefined }],
    extends: [base],
    otherContent: ['rate', 'bit', 'contains.weight'],
  });
  assert.deepEqual(infos[0].extends, []);
  assert.deepEqual(infos[0].otherContent, []);
});

test('two files collected onto the same existing twins under Merge: one twin each, no repeat warning', () => {
  const dtmi = 'dtmi:import:DrillHole;1';
  const onto = (sheet: string, property: string) => ({
    sheet: `hole_id (${sheet})`,
    derivedFrom: { sheet, column: 'hole_id' },
    target: { mode: 'existing', dtmi },
    twinId: { from: 'hole_id' },
    collect: [{ sheet, parentKey: 'hole_id', property, fields: [{ column: 'v' }] }],
  });
  const source = mergeSources([
    parseSource({ name: 'survey.csv', data: 'hole_id,v\nDH-1,1\nDH-1,2\n' }),
    parseSource({ name: 'assay.csv', data: 'hole_id,v\nDH-1,3\nDH-2,4\n' }),
  ]);
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [onto('survey', 'survey'), onto('assay', 'assay')],
    options: { conflictMode: 'MergeExisting' },
  });
  const t = transformSource(spec, source, {
    context: {
      models: [{ dtmi, properties: [], relationships: [] }],
      existingTwinIds: new Set(['dh-1']),
      existingTwinModels: new Map([['dh-1', dtmi]]),
    },
  });
  assert.equal(t.counts.twins, 2);
  assert.equal(t.counts.overwrites, 1);
  assert.equal(t.counts.creates, 1);
  assert.equal(issuesMatching(t, /repeats? a twin id/).length, 0);
  const twins = JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins;
  assert.ok(twins.every((row: Record<string, unknown>) => !('displayName' in row)));
  assert.ok(twins.every((row: { $metadata: { $model: string } }) => row.$metadata.$model === dtmi));
  // Replace clears what the first file's row wrote, so there it still warns
  const replace = transformSource({ ...spec, options: { ...spec.options, conflictMode: 'UpdateExisting' } }, source, {
    context: { models: [{ dtmi, properties: [], relationships: [] }], existingTwinIds: new Set(['dh-1']) },
  });
  assert.equal(issuesMatching(replace, /make the same 1 twin:.*so only its data stays/).length, 1);
});

test('columns added to a live import-owned model make one warning per model, naming them all', () => {
  const dtmi = 'dtmi:import:Pump;1';
  const source = parseSource({ name: 'pumps.csv', data: 'tag,a,b,c\nP-1,1,2,3\n' });
  const spec = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'pumps',
        target: { mode: 'existing', dtmi },
        twinId: { from: 'tag' },
        properties: ['a', 'b', 'c'].map((c) => ({ column: c, property: c })),
      },
    ],
  });
  const t = transformSource(spec, source, {
    context: { models: [{ dtmi, properties: [], relationships: [] }], existingTwinIds: new Set() },
  });
  assert.equal(t.modelPropertyAdds?.length, 3);
  assert.deepEqual(issuesMatching(t, /will be added/), [
    {
      severity: 'warning',
      message: `3 properties will be added to the import-owned model '${dtmi}': 'a', 'b', 'c'`,
    },
  ]);
});

test('a derived parent minting the ids a real sheet wrote still warns under Merge', () => {
  const source = mergeSources([
    parseSource({ name: 'collar.csv', data: 'hole_id,depth\nDH-1,100\nDH-2,90\n' }),
    parseSource({ name: 'geology.csv', data: 'hole_id,rock\nDH-1,granite\nDH-2,basalt\n' }),
  ]);
  const draft = (id: string) => ({ '@id': id, '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' });
  const parent = (dtmi: string, displayName: boolean) => ({
    sheet: 'hole_id (parents)',
    derivedFrom: { sheet: 'geology', column: 'hole_id' },
    target: { mode: 'proposeNew', draft: draft(dtmi) },
    twinId: { from: 'hole_id' },
    ...(displayName && { displayName: { from: 'hole_id' } }),
    collect: [{ sheet: 'geology', parentKey: 'hole_id', property: 'geology', fields: [{ column: 'rock' }] }],
  });
  const run = (p: ReturnType<typeof parent>) =>
    transformSource(
      MappingSpecSchema.parse({
        version: 1,
        entities: [
          {
            sheet: 'collar',
            target: { mode: 'proposeNew', draft: draft('dtmi:import:Collar;1') },
            twinId: { from: 'hole_id' },
            properties: [{ column: 'depth', property: 'depth' }],
          },
          p,
        ],
        options: { conflictMode: 'MergeExisting' },
      }),
      source,
      { context: { models: [], existingTwinIds: new Set() } },
    );
  // another model that does not define the collar's depth: the second write re-models the twin and drops it
  assert.equal(issuesMatching(run(parent('dtmi:import:HoleId;1', true)), /Merge would remove 'depth'/).length, 1);
  // the same model, but its displayName overwrites the collar's
  assert.equal(issuesMatching(run(parent('dtmi:import:Collar;1', true)), /make the same/).length, 1);
  // the same model and only its list: Merge keeps the collar's values
  assert.equal(issuesMatching(run(parent('dtmi:import:Collar;1', false)), /make the same/).length, 0);
});

const draft = (dtmi: string) => ({ '@id': dtmi, '@type': 'Interface', contents: [] });

test('two sheets making the same twins are named in full, with the data a caller needs to skip one', () => {
  const source = mergeSources([
    parseSource({ name: 'collars.csv', data: 'hole_id,depth\nDH-1,10\nDH-2,20\n' }),
    parseSource({ name: 'summary.csv', data: 'hole_id,grade\nDH-1,1\nDH-2,2\n' }),
  ]);
  const entity = (sheet: string, column: string, dtmi: string) => ({
    sheet,
    target: { mode: 'proposeNew', draft: draft(dtmi) },
    twinId: { from: 'hole_id' },
    properties: [{ column, property: column }],
  });
  const spec = (second: string) =>
    MappingSpecSchema.parse({
      version: 1,
      entities: [entity('collars', 'depth', 'dtmi:import:Hole;1'), entity('summary', 'grade', second)],
      options: { conflictMode: 'MergeExisting' },
    });
  const same = transformSource(spec('dtmi:import:Hole;1'), source, {
    context: { models: [], existingTwinIds: new Set() },
  });
  const issue = same.specIssues.find((i) => i.sameTwins);
  assert.deepEqual(issue?.sameTwins, { first: 'collars', second: 'summary', twins: 2 });
  assert.equal(
    issue?.message,
    "Sheets 'collars' and 'summary' make the same 2 twins: their ids are the same. Each gets the columns of both, and where both set a value, 'summary' wins. Skip one sheet if it should not write to these twins.",
  );
  assert.equal(issuesMatching(same, /repeat a twin id/).length, 0);
  // Merge's re-model drops what the later model does not define: `remodel_twin` in the core module.
  const moved = transformSource(spec('dtmi:import:Summary;1'), source, {
    context: { models: [], existingTwinIds: new Set() },
  });
  const lost = moved.specIssues.find((i) => i.sameTwins)!;
  assert.equal(lost.severity, 'error');
  assert.deepEqual(lost.sameTwins, { first: 'collars', second: 'summary', twins: 2 });
  assert.equal(
    lost.message,
    "Sheets 'collars' and 'summary' make the same 2 twins, on different models. Merge would remove 'depth' and their values: each twin ends up on the model 'summary' maps to, which does not define them. Map both sheets to one model, or skip one.",
  );
  // Nothing is lost when the later model defines the first sheet's columns.
  const definesDepth = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        entity('collars', 'depth', 'dtmi:import:Hole;1'),
        {
          ...entity('summary', 'grade', 'dtmi:import:Summary;1'),
          target: {
            mode: 'proposeNew',
            draft: {
              ...draft('dtmi:import:Summary;1'),
              contents: [{ '@type': 'Property', name: 'depth', schema: 'double' }],
            },
          },
        },
      ],
      options: { conflictMode: 'MergeExisting' },
    }),
    source,
    { context: { models: [], existingTwinIds: new Set() } },
  );
  const kept = definesDepth.specIssues.find((i) => i.sameTwins)!;
  assert.equal(kept.severity, 'warning');
  assert.match(kept.message, /Each gets the columns of both.*each twin ends up on the one 'summary' maps to/);
  // Each mode says what it does.
  const inMode = (conflictMode: string, second: string) =>
    transformSource(MappingSpecSchema.parse({ ...spec(second), options: { conflictMode } }), source, {
      context: { models: [], existingTwinIds: new Set() },
    }).specIssues.find((i) => i.sameTwins)!.message;
  assert.match(inMode('UpdateExisting', 'dtmi:import:Summary;1'), /only its data stays.*different models/);
  assert.match(inMode('SkipExisting', 'dtmi:import:Hole;1'), /'collars' is written first/);
  assert.match(inMode('FailOnConflict', 'dtmi:import:Hole;1'), /would stop at the first of them/);
});

test('two parents derived from key columns name a twin by that key, so they do not clash', () => {
  const source = mergeSources([
    parseSource({ name: 'assay.csv', data: 'hole_id,au\nDH-1,1\n' }),
    parseSource({ name: 'geology.csv', data: 'hole_id,rock\nDH-1,x\n' }),
  ]);
  const parent = (sheet: string, column: string) => ({
    sheet: `hole_id (${sheet})`,
    derivedFrom: { sheet, column: 'hole_id' },
    target: { mode: 'proposeNew', draft: draft('dtmi:import:Hole;1') },
    twinId: { from: 'hole_id' },
    displayName: { from: 'hole_id' },
    collect: [{ sheet, parentKey: 'hole_id', property: `${sheet}Rows`, fields: [{ column }] }],
  });
  const t = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [parent('assay', 'au'), parent('geology', 'rock')],
      options: { conflictMode: 'MergeExisting' },
    }),
    source,
    { context: { models: [], existingTwinIds: new Set() } },
  );
  assert.deepEqual(
    t.specIssues.filter((i) => i.sameTwins),
    [],
  );
});

test('one sheet collected onto two parents under one name replaces nothing, and twice onto one parent is refused', () => {
  const source = mergeSources([
    parseSource({ name: 'pumps.csv', data: 'id\nP-1\n' }),
    parseSource({ name: 'valves.csv', data: 'id\nV-1\n' }),
    parseSource({ name: 'readings.csv', data: 'owner,x\nP-1,1\nV-1,2\n' }),
  ]);
  const collect = { sheet: 'readings', parentKey: 'owner', property: 'readings', fields: [{ column: 'x' }] };
  const parent = (sheet: string, lists: unknown[]) => ({
    sheet,
    target: { mode: 'proposeNew', draft: draft(`dtmi:import:${sheet};1`) },
    twinId: { from: 'id' },
    collect: lists,
  });
  const run = (entities: unknown[]) =>
    transformSource(
      MappingSpecSchema.parse({ version: 1, entities, options: { conflictMode: 'MergeExisting' } }),
      source,
    );
  const onTwo = run([parent('pumps', [collect]), parent('valves', [collect])]);
  assert.deepEqual(
    onTwo.specIssues.filter((i) => i.severity === 'error'),
    [],
  );
  const twins = JSON.parse(onTwo.twinChunks[0]).digitalTwinsGraph.digitalTwins;
  assert.deepEqual(
    twins.map((t: { readings: string }) => JSON.parse(t.readings).length),
    [1, 1],
  );
  const twice = run([parent('pumps', [collect, collect])]);
  assert.equal(issuesMatching(twice, /already mapped/).length, 1);
});

test('two sheets collecting into one property name are an error, on one parent or on two', () => {
  const source = mergeSources([
    parseSource({ name: 'holes.csv', data: 'hole_id\nDH-1\n' }),
    parseSource({ name: 'pads.csv', data: 'pad_id\nP-1\n' }),
    parseSource({ name: 'assay.csv', data: 'hole_id,au\nDH-1,1\n' }),
    parseSource({ name: 'geology.csv', data: 'hole_id,rock\nDH-1,x\n' }),
    parseSource({ name: 'lifts.csv', data: 'pad_id,h\nP-1,2\n' }),
  ]);
  const child = (sheet: string, column: string, property: string, parentKey = 'hole_id') => ({
    sheet,
    parentKey,
    property,
    fields: [{ column }],
  });
  const parent = (sheet: string, from: string, collect: unknown[]) => ({
    sheet,
    target: { mode: 'proposeNew', draft: draft(`dtmi:import:${sheet};1`) },
    twinId: { from },
    collect,
  });
  const run = (entities: unknown[]) =>
    transformSource(
      MappingSpecSchema.parse({ version: 1, entities, options: { conflictMode: 'MergeExisting' } }),
      source,
    );
  const onOne = run([parent('holes', 'hole_id', [child('assay', 'au', 'rows'), child('geology', 'rock', 'rows')])]);
  assert.deepEqual(
    onOne.specIssues.map((i) => [i.severity, i.message]),
    [
      [
        'error',
        "Sheets 'assay', 'geology' all collect into 'rows', so the last one would replace the rows of the others. Give each sheet its own property name.",
      ],
    ],
  );
  const onTwo = run([
    parent('holes', 'hole_id', [child('assay', 'au', 'rows')]),
    parent('pads', 'pad_id', [child('lifts', 'h', 'rows', 'pad_id')]),
  ]);
  assert.equal(issuesMatching(onTwo, /all collect into 'rows'/).length, 1);
  assert.ok(onTwo.specIssues.some((i) => i.severity === 'error'));
});

test('a parent derived onto an existing model keeps the name of a twin that exists under Merge, and names a new one', () => {
  const dtmi = 'dtmi:import:Hole;1';
  const source = parseSource({ name: 'assay.csv', data: 'hole_id,au\nDH-1,1\nDH-2,2\n' });
  const spec = (conflictMode: string) =>
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'Holes',
          derivedFrom: { sheet: 'assay', column: 'hole_id' },
          target: { mode: 'existing', dtmi },
          twinId: { from: 'hole_id' },
          displayName: { from: 'hole_id' },
          collect: [{ sheet: 'assay', parentKey: 'hole_id', property: 'assays', fields: [{ column: 'au' }] }],
        },
      ],
      options: { conflictMode },
    });
  const context = {
    models: [{ dtmi, properties: [{ name: 'displayName', type: 'string' }], relationships: [] }],
    existingTwinIds: new Set(['dh-1']),
    existingTwinModels: new Map([['dh-1', dtmi]]),
  };
  const t = transformSource(spec('MergeExisting'), source, { context });
  const twins = JSON.parse(t.twinChunks[0]).digitalTwinsGraph.digitalTwins;
  assert.equal(twins.find((x: { $dtId: string }) => x.$dtId === 'dh-1').displayName, undefined);
  assert.equal(twins.find((x: { $dtId: string }) => x.$dtId === 'dh-2').displayName, 'DH-2');
  // what the dialog reads to name the overwritten properties
  assert.equal(t.overwriteEntities[0].displayName, undefined);
  // Replace clears the twin first, so there the name is written
  const replace = transformSource(spec('UpdateExisting'), source, { context });
  assert.equal(JSON.parse(replace.twinChunks[0]).digitalTwinsGraph.digitalTwins[0].displayName, 'DH-1');
});

test('a list counts the rows that land in it: not those its filter drops, nor those with no parent', () => {
  const source = mergeSources([
    parseSource({ name: 'holes.csv', data: 'hole_id\nDH-1\n' }),
    parseSource({ name: 'assay.csv', data: 'hole_id,au,keep\nDH-1,1,y\nDH-1,2,n\nDH-9,3,y\n' }),
  ]);
  const t = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'holes',
          target: { mode: 'proposeNew', draft: draft('dtmi:import:Hole;1') },
          twinId: { from: 'hole_id' },
          collect: [
            {
              sheet: 'assay',
              parentKey: 'hole_id',
              property: 'assays',
              fields: [{ column: 'au' }],
              where: [{ column: 'keep', op: 'equals', value: 'y' }],
            },
          ],
        },
      ],
      options: { conflictMode: 'MergeExisting' },
    }),
    source,
  );
  assert.deepEqual(t.counts.lists, [{ sheet: 'assay', property: 'assays', rows: 1, digests: new Map() }]);
  assert.equal(t.counts.sourceRows, 4);
  assert.equal(t.counts.skippedRows, 2);
});

test('sourceRows counts the rows of every sheet the mapping reads, once each', () => {
  const source = mergeSources([
    parseSource({ name: 'holes.csv', data: 'hole_id\nDH-1\nDH-2\n' }),
    parseSource({ name: 'assay.csv', data: 'hole_id,au\nDH-1,1\nDH-1,2\nDH-2,3\n' }),
    parseSource({ name: 'notes.csv', data: 'n\nignored\n' }),
  ]);
  const t = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'holes',
          target: { mode: 'proposeNew', draft: draft('dtmi:import:Hole;1') },
          twinId: { from: 'hole_id' },
          collect: [{ sheet: 'assay', parentKey: 'hole_id', property: 'assays', fields: [{ column: 'au' }] }],
        },
      ],
      options: { conflictMode: 'MergeExisting' },
    }),
    source,
  );
  assert.equal(t.counts.sourceRows, 5);
  assert.equal(t.counts.twins, 2);
  assert.deepEqual(t.counts.lists, [{ sheet: 'assay', property: 'assays', rows: 3, digests: new Map() }]);
  // a parent derived from its own child reads that one sheet
  const derived = transformSource(
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'hole_id (assay)',
          derivedFrom: { sheet: 'assay', column: 'hole_id' },
          target: { mode: 'existing', dtmi: 'dtmi:import:Hole;1' },
          twinId: { from: 'hole_id' },
          collect: [{ sheet: 'assay', parentKey: 'hole_id', property: 'assays', fields: [{ column: 'au' }] }],
        },
      ],
      options: { conflictMode: 'MergeExisting' },
    }),
    source,
  );
  assert.equal(derived.counts.sourceRows, 3);
});

test('a draft relationship whose target is no model in the project or the spec blocks (#1488)', () => {
  const source = parseSource({ name: 'assay.csv', data: 'sample_id,hole_id,au\nS1,H1,0.5\nS2,H1,0.7\n' });
  const holeContext: ValidationContext = {
    models: [{ dtmi: 'dtmi:import:DrillHole;1', properties: [], relationships: [] }],
  };
  const spec = (target: string, extra: MappingSpecInput['entities'] = []) =>
    MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'assay',
          target: {
            mode: 'proposeNew',
            draft: {
              '@id': 'dtmi:import:Sample;1',
              '@type': 'Interface',
              '@context': 'dtmi:dtdl:context;3',
              contents: [{ '@type': 'Relationship', name: 'hole', target }],
            },
          },
          twinId: { from: 'sample_id' },
        },
        ...extra,
      ],
    });
  const unknown = validateMapping(spec('dtmi:import:Hole;1'), source, holeContext);
  assert.equal(unknown.ok, false);
  assert.ok(
    unknown.specIssues.some(
      (i) => i.severity === 'error' && i.message.includes("'dtmi:import:Hole;1'") && i.message.includes("'hole'"),
    ),
  );
  // a model in the project, or a draft the same spec creates, resolves
  assert.equal(validateMapping(spec('dtmi:import:DrillHole;1'), source, holeContext).ok, true);
  const holeDraft = { '@id': 'dtmi:import:Hole;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' };
  const withHole = spec('dtmi:import:Hole;1', [
    { sheet: 'assay', target: { mode: 'proposeNew', draft: holeDraft }, twinId: { from: 'hole_id' } },
  ]);
  assert.ok(!validateMapping(withHole, source, holeContext).specIssues.some((i) => i.message.includes('Hole;1')));
});

// ---- links without a target ------------------------------------------------

const LINK_DRAFT = { '@id': 'dtmi:import:Pump;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' };
const linkSpec = (otherEnd: Record<string, unknown>, sheet = 'pumps', twinId = 'Tag') =>
  MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet,
        target: { mode: 'proposeNew', draft: LINK_DRAFT },
        twinId: { from: twinId },
        relationships: [{ name: 'contains', direction: 'in', otherEnd }],
      },
    ],
  });
const linkWarnings = (r: { specIssues: SpecIssue[] }) =>
  r.specIssues.filter((i) => i.severity === 'warning' && / links? /.test(i.message)).map((i) => i.message);

test('a parent that is in neither the file nor the project is counted, and the report says so', () => {
  const source = parseSource({ name: 'pumps.csv', data: 'Tag,Site\nP-1,site-a\nP-2,site-b\n' });
  const ctx: ValidationContext = { models: [], existingTwinIds: new Set(['site-a']) };
  const report = validateMapping(linkSpec({ fromColumn: 'Site' }), source, ctx);

  assert.equal(report.counts.relationships, 1);
  assert.equal(report.counts.unresolvedLinks, 1);
  assert.equal(report.counts.unverifiedLinks, 0);
  assert.equal(report.ok, true, 'the other rows still import');
  assert.deepEqual(linkWarnings(report), ['1 link has no target twin and will not be created']);
  assert.deepEqual(linkLossLines(report.counts), linkWarnings(report), 'a verdict repeats the same words');
});

test('a cross-sheet parent, a same-sheet parent, a delimiter parent and a template parent without a target all count', () => {
  const twoSheets = parseSource({
    name: 'plant.json',
    data: JSON.stringify({
      sites: [{ Code: 'S1' }],
      pumps: [
        { Tag: 'P-1', SiteCode: 'S1' },
        { Tag: 'P-2', SiteCode: 'S9' },
        { Tag: 'P-3', SiteCode: 'S8' },
      ],
    }),
  });
  const cross = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'sites',
        target: { mode: 'proposeNew', draft: { ...LINK_DRAFT, '@id': 'dtmi:import:Site;1' } },
        twinId: { from: 'Code' },
      },
      {
        sheet: 'pumps',
        target: { mode: 'proposeNew', draft: LINK_DRAFT },
        twinId: { from: 'Tag' },
        relationships: [
          {
            name: 'contains',
            direction: 'in',
            otherEnd: { fromColumn: 'SiteCode', crossSheet: { sheet: 'sites', keyColumn: 'Code' } },
          },
        ],
      },
    ],
  });
  // no context: a cross-sheet miss is a miss in the file itself
  const crossed = transformSource(cross, twoSheets);
  assert.equal(crossed.counts.relationships, 1);
  assert.equal(crossed.counts.unresolvedLinks, 2);
  assert.deepEqual(linkWarnings(crossed), ['2 links have no target twin and will not be created']);

  const ctx: ValidationContext = { models: [], existingTwinIds: new Set() };
  const count = (csv: string, otherEnd: Record<string, unknown>, twinId = 'Tag') => {
    const t = transformSource(linkSpec(otherEnd, 'tree', twinId), parseSource({ name: 'tree.csv', data: csv }), {
      context: ctx,
    });
    return [t.counts.relationships, t.counts.unresolvedLinks];
  };
  assert.deepEqual(count('Tag,Parent\nDam,\nPond,Dam\nWeir,Lake\n', { fromColumn: 'Parent' }), [1, 1], 'same sheet');
  assert.deepEqual(
    count('Path\nDam\nDam/Pond\nLake/Weir\n', { fromColumn: 'Path', parentDelimiter: '/' }, 'Path'),
    [1, 1],
    'delimiter',
  );
  assert.deepEqual(count('Tag,Area\nP-1,10\n', { fromColumn: 'Area', template: 'area.{value}' }), [0, 1], 'template');
  assert.deepEqual(count('Tag,Parent\nP-1,###\n', { fromColumn: 'Parent' }), [0, 1], 'a value that makes no twin id');
  // a row hung under itself by its own key is skipped on purpose: no target is missing
  assert.deepEqual(count('Tag,Parent\nDam,Dam\n', { fromColumn: 'Parent' }), [0, 0], 'a self-link');
});

test('a parent value that makes no twin id is named on its row, not dropped in silence', () => {
  const source = parseSource({ name: 'pumps.csv', data: 'Tag,Site\nP-1,###\n' });
  const t = transformSource(linkSpec({ fromColumn: 'Site' }), source);
  const row = t.rowResults.find((r) => r.twinId === 'p-1')!;
  assert.equal(row.status, 'warning');
  assert.match(row.messages.join(), /contains: '###' is not a usable twin id/);
  assert.equal(t.counts.unresolvedLinks, 1, 'with or without a context: no project twin has an empty id');
});

test('without a context a target outside the file is not checked: sent, and counted apart from the links', () => {
  const source = parseSource({ name: 'pumps.csv', data: 'Tag,Site\nSite-A,\nP-1,Site-A\nP-2,site-b\n' });
  const t = transformSource(linkSpec({ fromColumn: 'Site' }), source);

  assert.equal(t.counts.relationships, 1, 'only the link whose target is in the file');
  assert.equal(t.counts.unverifiedLinks, 1);
  assert.equal(t.counts.unresolvedLinks, 0);
  const rels = t.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships);
  assert.equal(rels.length, 2, 'the server still gets it, and creates it when the target exists');
  assert.deepEqual(linkWarnings(t), [
    '1 link has a target twin that is not in the file, and the project was not checked: the server creates a link only when its target twin exists',
  ]);
  const row = t.rowResults.find((r) => r.twinId === 'p-2')!;
  assert.equal(row.status, 'warning');
  assert.match(row.messages.join(), /'site-b' is not in the file, and the project was not checked/);
  assert.equal(reportFromTransform(t).ok, true);
});

// One workbook that plants a cell for every form of link the engine reads. Every link cell a row
// asks for is written, or counted as left out (unresolvedLinks) or as sent unchecked
// (unverifiedLinks), and each count reaches the report as a spec warning.
const PLANT = parseSource({
  name: 'plant.json',
  data: JSON.stringify({
    // plain twin id
    Areas: [
      { Code: 'dam', Parent: '' }, // empty: asks for nothing
      { Code: 'pond', Parent: 'dam' }, // in the file: written
      { Code: 'weir', Parent: 'site-a' }, // in the project: written; no context: unverified
      { Code: 'lake', Parent: 'site-z' }, // nowhere: unresolved; no context: unverified
      { Code: 'moat', Parent: '-' }, // a placeholder that makes no twin id: unresolved
      { Code: 'well', Parent: 'well' }, // EXCEPTION: hung under itself, skipped, counted nowhere
      { Code: '', Parent: 'dam' }, // EXCEPTION: the row makes no twin (an error row), so its link is never read
    ],
    // cross-sheet lookup
    Pumps: [
      { Tag: 'p-1', AreaCode: 'pond' }, // written
      { Tag: 'p-2', AreaCode: 'nowhere' }, // no row with that key: unresolved
      { Tag: 'p-3', AreaCode: '' }, // empty
    ],
    // same-sheet lookup
    Valves: [
      { Tag: 'v-1', Code: 'V1', Upstream: '' }, // empty
      { Tag: 'v-2', Code: 'V2', Upstream: 'V1' }, // written
      { Tag: 'v-3', Code: 'V3', Upstream: 'V9' }, // unresolved
    ],
    // delimiter list
    Roads: [
      { Path: 'HaulRoads' }, // EXCEPTION: a root, no parent segment: asks for nothing
      { Path: 'HaulRoads/North' }, // written
      { Path: 'ServiceRoads/East' }, // nowhere: unresolved; no context: unverified
    ],
    // template
    Notes: [
      { Tag: 'n-1', Area: 'A1' }, // area.A1 is in the project: written; no context: unverified
      { Tag: 'n-2', Area: 'A2' }, // nowhere: unresolved; no context: unverified
    ],
    // a lookup sheet that is not mapped: every link of the relationship is left out
    Tanks: [
      { Tag: 't-1', Site: 'S1' }, // unresolved
      { Tag: 't-2', Site: 'S2' }, // unresolved
    ],
    Sites: [{ Code: 'S1' }, { Code: 'S2' }],
  }),
});
const plantEntity = (sheet: string, twinId: string, otherEnd: Record<string, unknown>) => ({
  sheet,
  target: { mode: 'proposeNew', draft: { ...LINK_DRAFT, '@id': `dtmi:import:${sheet};1` } },
  twinId: { from: twinId },
  relationships: [{ name: 'contains', direction: 'in', otherEnd }],
});
const PLANT_SPEC = MappingSpecSchema.parse({
  version: 1,
  entities: [
    plantEntity('Areas', 'Code', { fromColumn: 'Parent', resolve: 'twinId' }),
    plantEntity('Pumps', 'Tag', { fromColumn: 'AreaCode', crossSheet: { sheet: 'Areas', keyColumn: 'Code' } }),
    plantEntity('Valves', 'Tag', { fromColumn: 'Upstream', crossSheet: { sheet: 'Valves', keyColumn: 'Code' } }),
    plantEntity('Roads', 'Path', { fromColumn: 'Path', parentDelimiter: '/' }),
    plantEntity('Notes', 'Tag', { fromColumn: 'Area', template: 'area.{value}' }),
    plantEntity('Tanks', 'Tag', { fromColumn: 'Site', crossSheet: { sheet: 'Sites', keyColumn: 'Code' } }),
  ],
});
// 17 non-empty link cells, less the three marked EXCEPTION above
const LINKS_ASKED = 17 - 3;

test('every link a sheet asks for is written or counted, and every count is a spec warning', () => {
  const otherEndKeys = new Set(
    PLANT_SPEC.entities.flatMap((e) => e.relationships.flatMap((r) => Object.keys(r.otherEnd))),
  );
  assert.deepEqual(
    Object.keys(RelationshipMappingSchema.shape.otherEnd.shape).filter((k) => !otherEndKeys.has(k)),
    [],
    'the workbook plants every otherEnd form',
  );

  const ctx: ValidationContext = { models: [], existingTwinIds: new Set(['site-a', 'area.A1']) };
  for (const [label, t, written, unresolved, unverified] of [
    ['with a context', transformSource(PLANT_SPEC, PLANT, { context: ctx }), 6, 8, 0],
    ['without a context', transformSource(PLANT_SPEC, PLANT), 4, 5, 5],
  ] as const) {
    assert.deepEqual(
      [t.counts.relationships, t.counts.unresolvedLinks, t.counts.unverifiedLinks],
      [written, unresolved, unverified],
      label,
    );
    // every count of a link not written: today unresolvedLinks and unverifiedLinks; a new one joins the sum
    const lossKeys = Object.keys(t.counts).filter((k) => k.endsWith('Links')) as (keyof typeof t.counts)[];
    assert.ok(lossKeys.includes('unresolvedLinks') && lossKeys.includes('unverifiedLinks'), label);
    const lost = lossKeys.reduce((n, k) => n + (t.counts[k] as number), 0);
    assert.equal(t.counts.relationships + lost, LINKS_ASKED, `${label}: asked = written + left out + unchecked`);
    for (const k of lossKeys) assert.equal(linkLossLines({ [k]: 1 }).length, 1, `${k} reaches a verdict`);

    // an unverified link is still sent; it is counted apart from relationships, not left out
    const sent = t.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships);
    assert.equal(sent.length, t.counts.relationships + t.counts.unverifiedLinks!, label);
    // one spec warning per kind that is not zero, in the words a verdict repeats
    assert.deepEqual(linkWarnings(t), linkLossLines(t.counts), label);
    assert.equal(linkWarnings(t).length, lossKeys.filter((k) => t.counts[k]).length, label);
    assert.equal(reportFromTransform(t).ok, true, `${label}: a partial loss is a warning`);

    // the exceptions are visible on their rows, not in the counts
    const areas = t.rowResults.filter((r) => r.sheet === 'Areas');
    assert.match(areas.find((r) => r.twinId === 'well')!.messages.join(), /would link to itself — skipped/);
    assert.equal(areas.find((r) => r.twinId === '')!.status, 'error');
  }
});

test('a crossSheet lookup on the sheet itself links in both directions and skips a self-link', () => {
  const source = parseSource({
    name: 'areas.csv',
    data: 'Code,Name,ParentCode\nA1,Plant,\nA2,Hall,A1\nA3,Loop,A3\n',
  });
  const edges = (direction: 'in' | 'out') => {
    const spec = MappingSpecSchema.parse({
      version: 1,
      entities: [
        {
          sheet: 'areas',
          target: { mode: 'proposeNew', draft: LINK_DRAFT },
          twinId: { from: 'Code' },
          relationships: [
            {
              name: 'contains',
              direction,
              otherEnd: { fromColumn: 'ParentCode', crossSheet: { sheet: 'areas', keyColumn: 'Code' } },
            },
          ],
        },
      ],
    });
    const t = transformSource(spec, source);
    assert.equal(t.counts.unresolvedLinks, 0, 'the self-link is skipped, not missing');
    return t.relationshipChunks
      .flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships)
      .map((r: { $sourceId: string; $targetId: string }) => [r.$sourceId, r.$targetId]);
  };
  assert.deepEqual(edges('in'), [['a1', 'a2']], 'in: the looked-up twin is the source');
  assert.deepEqual(edges('out'), [['a2', 'a1']], 'out: this row is the source');
});
