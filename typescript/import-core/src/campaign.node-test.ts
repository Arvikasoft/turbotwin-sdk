/**
 * Campaign runner + the AcmePlant campaign expressed
 * as ONE campaign document. Run: npm test
 *
 * The AcmePlant fixture at the bottom is the point of the exercise: the five
 * hand-scripted runs of `tools/acmeplant-import/acmeplant-excel-import.mts`, its
 * two row classifiers, its three synthetic sheets and its `--relink` pass,
 * expressed as data. It does not byte-match the runner (see FIXTURE NOTES) —
 * it proves the shape is expressible and executes end to end.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { CampaignSchema, runCampaign, type CampaignCallbacks, type CampaignInput, type RelationshipRef } from './index';
import type { ParsedSheet, ParsedSource } from './adapters';

// ============================================================================
// Harness
// ============================================================================

function source(name: string, sheets: ParsedSheet[]): ParsedSource {
  return { kind: 'xlsx', name, sheets };
}

interface Captured {
  cb: CampaignCallbacks;
  /** `${step}:${stage}` in call order */
  calls: string[];
  twins: () => { id: string; model: string }[];
  rels: () => RelationshipRef[];
  receipts: { step: string; ids: string[] }[];
  added: RelationshipRef[];
}

function capture(live: RelationshipRef[] = [], failOn?: (r: RelationshipRef) => boolean): Captured {
  const calls: string[] = [];
  const chunks: { stage: string; json: string }[] = [];
  const receipts: Captured['receipts'] = [];
  const added: RelationshipRef[] = [];
  return {
    calls,
    receipts,
    added,
    twins: () =>
      chunks
        .filter((c) => c.stage === 'twins')
        .flatMap((c) => JSON.parse(c.json).digitalTwinsGraph.digitalTwins)
        .map((t: { $dtId: string; $metadata: { $model: string } }) => ({
          id: t.$dtId,
          model: t.$metadata.$model,
        })),
    rels: () =>
      chunks
        .filter((c) => c.stage === 'relationships')
        .flatMap((c) => JSON.parse(c.json).digitalTwinsGraph.relationships)
        .map((r: { $sourceId: string; $targetId: string; $relationshipName: string }) => ({
          sourceId: r.$sourceId,
          targetId: r.$targetId,
          name: r.$relationshipName,
        })),
    cb: {
      callReducer: async (graphJson, stage, step) => {
        calls.push(`${step.name}:${stage}`);
        chunks.push({ stage, json: graphJson });
      },
      recordRun: async (r) => {
        receipts.push({ step: r.step, ids: JSON.parse(r.createdIdsJson) });
      },
      liveRelationships: async () => live,
      addRelationship: async (r) => {
        if (failOn?.(r)) throw new Error('target twin does not exist');
        added.push(r);
      },
    },
  };
}

const PUMP_DRAFT = {
  '@id': 'dtmi:test:Pump;1',
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Pump',
  contents: [
    { '@type': 'Property', name: 'displayName', schema: 'string' },
    { '@type': 'Relationship', name: 'contains' },
  ],
};

const SITE_SHEET: ParsedSheet = {
  name: 'sites',
  columns: ['Site'],
  rows: [{ Site: 'north' }, { Site: 'south' }],
};
const PUMP_SHEET: ParsedSheet = {
  name: 'pumps',
  columns: ['Tag', 'Site'],
  rows: [
    { Tag: 'P-1', Site: 'north' },
    { Tag: 'P-2', Site: 'south' },
  ],
};

/** step 1 mints the site twins; step 2's pumps hang off them — the cross-step case */
function twoStepCampaign(overrides: Partial<CampaignInput['steps'][number]> = {}): CampaignInput {
  return {
    kind: 'campaign',
    version: 1,
    steps: [
      {
        name: 'sites',
        source: 'sites',
        spec: {
          version: 1,
          entities: [
            {
              sheet: 'sites',
              target: { mode: 'proposeNew', draft: PUMP_DRAFT },
              twinId: { from: 'Site' },
            },
          ],
        },
        ...overrides,
      },
      {
        name: 'pumps',
        source: 'pumps',
        spec: {
          version: 1,
          entities: [
            {
              sheet: 'pumps',
              target: { mode: 'proposeNew', draft: PUMP_DRAFT },
              twinId: { from: 'Tag' },
              relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Site' } }],
            },
          ],
        },
      },
    ],
  };
}

const TWO_SOURCES = {
  sites: source('sites.xlsx', [SITE_SHEET]),
  pumps: source('pumps.xlsx', [PUMP_SHEET]),
};

// ============================================================================
// Runner
// ============================================================================

test('steps run in declaration order, models before twins before relationships', async () => {
  const c = capture();
  const result = await runCampaign(twoStepCampaign(), c.cb, { sources: TWO_SOURCES });

  assert.deepEqual(
    result.steps.map((s) => [s.name, s.status]),
    [
      ['sites', 'applied'],
      ['pumps', 'applied'],
    ],
  );
  assert.deepEqual(c.calls, ['sites:models', 'sites:twins', 'pumps:models', 'pumps:twins', 'pumps:relationships']);
});

test("a later step links to an EARLIER step's twins (the cross-run relationship trap)", async () => {
  const c = capture();
  await runCampaign(twoStepCampaign(), c.cb, { sources: TWO_SOURCES });
  assert.deepEqual(c.rels(), [
    { sourceId: 'north', targetId: 'p-1', name: 'contains' },
    { sourceId: 'south', targetId: 'p-2', name: 'contains' },
  ]);

  // control: the same step on its own drops both — the site twins are neither
  // in its file nor in its context, so transformSource cannot resolve them.
  const alone = capture();
  const campaign = twoStepCampaign();
  await runCampaign({ ...campaign, steps: [campaign.steps[1]] }, alone.cb, { sources: TWO_SOURCES });
  assert.deepEqual(alone.rels(), []);
});

test('an optIn step is skipped by default, still feeds context, and runs when named in `only`', async () => {
  const skipped = capture();
  const result = await runCampaign(twoStepCampaign({ optIn: true }), skipped.cb, {
    sources: TWO_SOURCES,
  });
  assert.deepEqual(
    result.steps.map((s) => [s.name, s.status]),
    [
      ['sites', 'skipped'],
      ['pumps', 'applied'],
    ],
  );
  assert.equal(skipped.calls.filter((c) => c.startsWith('sites:')).length, 0);
  // …but the pumps still found their parents: a skipped step's twins exist
  // server-side from an earlier campaign run.
  assert.equal(skipped.rels().length, 2);

  const only = capture();
  const named = await runCampaign(twoStepCampaign({ optIn: true }), only.cb, {
    sources: TWO_SOURCES,
    only: ['sites'],
  });
  assert.deepEqual(
    named.steps.map((s) => [s.name, s.status]),
    [
      ['sites', 'applied'],
      ['pumps', 'skipped'],
    ],
  );
});

test('a dry run validates every step and calls no reducer', async () => {
  const c = capture();
  const result = await runCampaign(twoStepCampaign(), c.cb, {
    sources: TWO_SOURCES,
    dryRun: true,
  });
  assert.deepEqual(
    result.steps.map((s) => s.status),
    ['validated', 'validated'],
  );
  assert.deepEqual(c.calls, []);
  assert.deepEqual(c.receipts, []);
  assert.equal(result.steps[1].report.counts.relationships, 2, 'dry run still resolves cross-step targets');
});

test('a step with spec ERRORS stops the campaign', async () => {
  const campaign = twoStepCampaign();
  campaign.steps[0].spec.entities[0].sheet = 'no-such-sheet';
  const c = capture();
  const result = await runCampaign(campaign, c.cb, { sources: TWO_SOURCES });

  assert.deepEqual(
    result.steps.map((s) => [s.name, s.status]),
    [['sites', 'blocked']],
  );
  assert.deepEqual(c.calls, [], 'nothing is applied once a step is blocked');
});

test('receipts carry each step‘s created twin ids', async () => {
  const c = capture();
  const result = await runCampaign(twoStepCampaign(), c.cb, { sources: TWO_SOURCES });
  assert.deepEqual(c.receipts, [
    { step: 'sites', ids: ['north', 'south'] },
    { step: 'pumps', ids: ['p-1', 'p-2'] },
  ]);
  assert.ok(
    result.steps.every((s) => s.runId),
    'every applied step gets a run id to undo by',
  );
});

test('relink adds only what the database is missing, and counts failures', async () => {
  const campaign = { ...twoStepCampaign(), postSteps: ['relink' as const] };
  const c = capture([{ sourceId: 'north', targetId: 'p-1', name: 'contains' }], (r) => r.targetId === 'p-2');
  const result = await runCampaign(campaign, c.cb, { sources: TWO_SOURCES });

  assert.deepEqual(result.relink, {
    expected: 2,
    live: 1,
    missing: 1,
    added: 0,
    failed: 1,
    failures: ['south -> p-2 (contains): Error: target twin does not exist'],
  });

  const healthy = capture([]);
  const repaired = await runCampaign(campaign, healthy.cb, { sources: TWO_SOURCES });
  assert.equal(repaired.relink?.added, 2);
  assert.deepEqual(
    healthy.added.map((r) => r.targetId),
    ['p-1', 'p-2'],
  );
});

test('a dry run reconciles without writing', async () => {
  const campaign = { ...twoStepCampaign(), postSteps: ['relink' as const] };
  const c = capture([]);
  const result = await runCampaign(campaign, c.cb, { sources: TWO_SOURCES, dryRun: true });
  assert.equal(result.relink?.missing, 2);
  assert.deepEqual(c.added, [], 'dry run reports the gap, repairs nothing');
});

test('post-steps: relink is built in, everything else needs a handler', async () => {
  const c = capture([]);
  let located = false;
  await runCampaign({ ...twoStepCampaign(), postSteps: ['locate'] }, c.cb, {
    sources: TWO_SOURCES,
    postStepHandlers: {
      locate: async (result) => {
        located = result.steps.length === 2;
      },
    },
  });
  assert.ok(located, 'the handler sees the finished step results');
});

test('a missing post-step handler is refused BEFORE anything is written', async () => {
  const c = capture([]);
  await assert.rejects(
    runCampaign({ ...twoStepCampaign(), postSteps: ['locate'] }, c.cb, { sources: TWO_SOURCES }),
    /postStepHandlers/,
  );
  // The old check fired after every step had applied, so the throw discarded
  // the result — and with it every runId, the only undo handle on the twins
  // that had just been created.
  assert.deepEqual(c.calls, [], 'nothing may be written by a campaign that cannot finish');
  assert.deepEqual(c.receipts, []);
});

test('a missing relink callback is refused before anything is written', async () => {
  const c = capture([]);
  const noAdd = { ...c.cb, addRelationship: undefined };
  await assert.rejects(
    runCampaign({ ...twoStepCampaign(), postSteps: ['relink'] }, noAdd, { sources: TWO_SOURCES }),
    /addRelationship/,
  );
  assert.deepEqual(c.calls, []);
});

test('a cancelled step still records a receipt, so its twins can be undone', async () => {
  const c = capture([]);
  let chunks = 0;
  const statuses: string[] = [];
  const cb: CampaignCallbacks = {
    ...c.cb,
    isCancelled: () => chunks > 0,
    callReducer: async (json, stage, step) => {
      chunks += 1;
      await c.cb.callReducer(json, stage, step);
    },
    recordRun: async (r) => {
      statuses.push(r.status);
      await c.cb.recordRun!(r);
    },
  };
  const result = await runCampaign(twoStepCampaign(), cb, { sources: TWO_SOURCES });
  assert.ok(result.cancelled);
  assert.ok(chunks > 0, 'chunks landed server-side before the cancel was seen');
  assert.deepEqual(statuses, ['cancelled'], "record_import_run's 'cancelled' status exists for this");
  assert.ok(result.steps[0].runId, 'and the caller gets the runId to undo with');
});

test('a failed receipt write is reported, not thrown', async () => {
  const c = capture([]);
  const cb: CampaignCallbacks = {
    ...c.cb,
    recordRun: async () => {
      throw new Error('530 nope');
    },
  };
  const result = await runCampaign(twoStepCampaign(), cb, { sources: TWO_SOURCES });
  assert.equal(result.steps.length, 2, 'the campaign finishes');
  assert.match(result.steps[0].receiptError!, /530 nope/);
  assert.equal(result.steps[0].runId, undefined, 'no receipt, no undo handle — say so rather than lie');
});

test('a dry run does not invoke post-step handlers (they call writing reducers)', async () => {
  const c = capture([]);
  let ran = false;
  const result = await runCampaign({ ...twoStepCampaign(), postSteps: ['locate'] }, c.cb, {
    sources: TWO_SOURCES,
    dryRun: true,
    postStepHandlers: {
      locate: async () => {
        ran = true;
      },
    },
  });
  assert.equal(ran, false, "'locate' is match_scene_nodes_to_twins — a dry run writes nothing");
  assert.deepEqual(c.calls, []);
  assert.equal(result.steps.length, 2);
});

test('post-steps do not run when the campaign stopped early', async () => {
  const campaign = { ...twoStepCampaign(), postSteps: ['relink' as const] };
  campaign.steps[0].spec.entities[0].sheet = 'no-such-sheet';
  const c = capture([]);
  const result = await runCampaign(campaign, c.cb, { sources: TWO_SOURCES });
  assert.equal(result.relink, undefined, 'reconciling a half-applied campaign would delete nothing and add junk');
});

test('duplicate step names are rejected by the schema', () => {
  const campaign = twoStepCampaign();
  campaign.steps[1].name = 'sites';
  assert.throws(() => CampaignSchema.parse(campaign), /duplicate step name 'sites'/);
});

test('an unresolvable step source names the step', async () => {
  const c = capture();
  await assert.rejects(
    runCampaign(twoStepCampaign(), c.cb, { sources: { sites: TWO_SOURCES.sites } }),
    /campaign step 'pumps': no source named 'pumps'/,
  );
  // …and with several sources, an unlabelled step is a hard error, not a guess
  const campaign = twoStepCampaign();
  delete campaign.steps[0].source;
  await assert.rejects(
    runCampaign(campaign, c.cb, { sources: TWO_SOURCES }),
    /has no 'source' and there are 2 sources/,
  );
});

test('a single source needs no step labels', async () => {
  const campaign = twoStepCampaign();
  delete campaign.steps[0].source;
  delete campaign.steps[1].source;
  campaign.steps[0].spec.entities[0].sheet = 'pumps';
  campaign.steps[0].spec.entities[0].twinId = { from: 'Site' };
  const c = capture();
  const result = await runCampaign(campaign, c.cb, { sources: { only: TWO_SOURCES.pumps } });
  assert.deepEqual(
    result.steps.map((s) => s.status),
    ['applied', 'applied'],
  );
});

// ============================================================================
// THE ACMEPLANT CAMPAIGN — the whole 2026-08 campaign as one document
// ============================================================================
//
// FIXTURE NOTES — what the declarative form does NOT capture (each one is a
// P2 follow-up, not a blocker; the runner needed a script for them):
//   * the area-code ALLOWLIST. The runner gated its `__areaCode` extraction on
//     the 30 known area codes from another sheet; a derivedColumn can only
//     assert the SHAPE (`\d{5}-[A-Z]{2,4}-\d+`). A `map`-with-allowlist or a
//     cross-sheet `in` filter would close it.
//   * the same allowlist as a row filter on the Area-Floc comparison sheet,
//     replaced here by a shape filter (`__isArea`).
//   * column ALIASING. `Matched L3 = __EMPTY_4 || __EMPTY_2` is expressed as a
//     derived column with a passthrough `regexExtract` — first non-empty
//     source column wins, which is exactly the runner's `||`, but reads as a
//     trick. A `copyColumn`/passthrough form would say it plainly.
// Everything else is data: the 91-code SAP classifier is `map`, the keyword
// classifier is `keywordRules`, the 14 near-identical model entities collapse
// into ONE `proposeNewByColumn`, and the two synthetic fleet sheets are
// `derivedFrom` + `constantColumn`.

const FLOC_BASE_DTMI = 'dtmi:acmeplant:FunctionalLocation;1';
const TAG_BASE_DTMI = 'dtmi:acmeplant:PlantTag;1';

const FLOC_DRAFT = {
  '@id': FLOC_BASE_DTMI,
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Functional Location',
  contents: [
    { '@type': 'Property', name: 'displayName', schema: 'string' },
    { '@type': 'Property', name: 'flocCode', schema: 'string' },
    { '@type': 'Property', name: 'description', schema: 'string' },
    { '@type': 'Property', name: 'level', schema: 'integer' },
    { '@type': 'Property', name: 'objectType', schema: 'string' },
    { '@type': 'Property', name: 'costCenter', schema: 'string' },
    { '@type': 'Relationship', name: 'contains' },
  ],
};

/** the 13 SAP system submodels — thin extends-shells over the base */
const SYSTEMS: Record<string, string> = {
  ElectricalPower: 'Electrical & Power',
  InstrumentationControl: 'Instrumentation & Control',
  SafetyFire: 'Safety & Fire',
  Security: 'Site Security',
  HvacAir: 'HVAC, Air & Ventilation',
  WaterDewatering: 'Water & Dewatering',
  PumpingPiping: 'Pumping & Piping',
  TanksVessels: 'Tanks & Vessels',
  BuildingsFacilities: 'Buildings & Facilities',
  MaterialsHandling: 'Materials Handling',
  ProcessEquipment: 'Process Equipment',
  ShaftsHoisting: 'Shafts & Hoisting',
  SiteVehicles: 'Site Vehicles & Mobile Plant',
};
const systemDtmi = (key: string) => `dtmi:acmeplant:floc:${key};1`;

/**
 * A submodel draft carries the base's FULL property list, never `contents: []`
 * — an empty child cascade-deleted 7,699 twins' property values on 2026-08-26.
 * Guarded server-side since P1; the declaration keeps the diff empty anyway.
 */
const extendsDraft = (id: string, name: string, base: typeof FLOC_DRAFT) => ({
  '@id': id,
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: name,
  extends: base['@id'],
  contents: base.contents.filter((c) => c['@type'] === 'Property'),
});

const systemDrafts = Object.fromEntries(
  Object.entries(SYSTEMS).map(([key, name]) => [key, extendsDraft(systemDtmi(key), name, FLOC_DRAFT)]),
);

/** SAP Object Type → system key (91 codes live; a representative slice here) */
const OT_SYSTEM: Record<string, string> = {
  PWTR: 'ElectricalPower',
  PWDB: 'ElectricalPower',
  MEFM: 'InstrumentationControl',
  SFSY: 'SafetyFire',
  ACHV: 'HvacAir',
  PUCE: 'PumpingPiping',
  TACT: 'TanksVessels',
  BGGN: 'BuildingsFacilities',
  CNBR: 'MaterialsHandling',
  CEEW: 'ProcessEquipment',
  SHMV: 'ShaftsHoisting',
  LV4D: 'SiteVehicles',
};

/** description-keyword classifier — ORDER MATTERS, first match wins */
const DESC_RULES = [
  { pattern: 'fire|safety|rescue|refuge|emergency|explosive', value: 'SafetyFire' },
  { pattern: 'fence|security|door overhead', value: 'Security' },
  { pattern: 'instrument|sensor|analyz|xray|particle|control system|communication', value: 'InstrumentationControl' },
  { pattern: 'power|transformer|substation|electrical|generator|lighting|\\bhv\\b', value: 'ElectricalPower' },
  { pattern: 'water|dewatering|sewage|stormwater|pond|discharge', value: 'WaterDewatering' },
  { pattern: '\\bair\\b|compressor|ventilation|hvac|\\bfans?\\b', value: 'HvacAir' },
  { pattern: 'pump|pipeline|piping', value: 'PumpingPiping' },
  { pattern: '\\btanks?\\b|vessel|silo', value: 'TanksVessels' },
  { pattern: 'hoist|shaft|winch|portal|headframe', value: 'ShaftsHoisting' },
  { pattern: 'fleet|vehicle|mobile|carrier|forklift|trailer|truck', value: 'SiteVehicles' },
  { pattern: 'crane|convey|feeder|rock breaker|\\bbins?\\b', value: 'MaterialsHandling' },
  {
    pattern: 'building|bldg|facilit|warehouse|office|camp|parcel|civil|propert|laborator|workshop',
    value: 'BuildingsFacilities',
  },
  {
    pattern:
      'reagent|circuit|metals removal|selen|flotation|paste|concentrate|cyanide|thicken|grinding|crush|\\bmill\\b|process',
    value: 'ProcessEquipment',
  },
];

const AREA_DRAFT = {
  '@id': 'dtmi:acmeplant:Area;1',
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Plant Area',
  contents: [
    { '@type': 'Property', name: 'displayName', schema: 'string' },
    { '@type': 'Property', name: 'areaCode', schema: 'string' },
    { '@type': 'Property', name: 'description', schema: 'string' },
    { '@type': 'Property', name: 'processCategory', schema: 'string' },
    { '@type': 'Relationship', name: 'contains' },
    { '@type': 'Relationship', name: 'mappedFloc' },
  ],
};

const TAG_DRAFT = {
  '@id': TAG_BASE_DTMI,
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Plant Equipment Tag',
  contents: [
    { '@type': 'Property', name: 'displayName', schema: 'string' },
    { '@type': 'Property', name: 'tag', schema: 'string' },
    { '@type': 'Property', name: 'discipline', schema: 'string' },
    { '@type': 'Property', name: 'areaCode', schema: 'string' },
  ],
};
const TAG_DISCIPLINES: Record<string, string> = {
  INST: 'Instrumentation Tag',
  MECH: 'Mechanical Tag',
  ELEC: 'Electrical Tag',
  PIPE: 'Piping Tag',
};
const tagDrafts = Object.fromEntries(
  Object.entries(TAG_DISCIPLINES).map(([key, name]) => [
    key,
    extendsDraft(`dtmi:acmeplant:tag:${key.toLowerCase()};1`, name, TAG_DRAFT),
  ]),
);

const FLEET_GROUP_DRAFT = {
  '@id': 'dtmi:acmeplant:FleetGroup;1',
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Fleet Group',
  contents: [
    { '@type': 'Property', name: 'displayName', schema: 'string' },
    { '@type': 'Relationship', name: 'contains' },
  ],
};
const MOBILE_DRAFT = {
  '@id': 'dtmi:acmeplant:MobileEquipment;1',
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Mobile Equipment',
  contents: [
    { '@type': 'Property', name: 'displayName', schema: 'string' },
    { '@type': 'Property', name: 'assetId', schema: 'string' },
    { '@type': 'Property', name: 'oem', schema: 'string' },
    { '@type': 'Property', name: 'package', schema: 'string' },
  ],
};

/** MergeExisting (P1) is what makes a multi-step campaign safe to re-run */
const OPTIONS = { conflictMode: 'MergeExisting' as const, chunkBytes: 900_000 };
const FLOC_PROPS = [
  { column: 'Functional Loc.', property: 'flocCode' },
  { column: 'Description', property: 'description' },
];

const AREA_FLOC_ENTITY = {
  sheet: 'Area-Floc Comparison',
  where: [{ column: '__isArea', op: 'notEmpty' as const }],
  target: { mode: 'proposeNew' as const, draft: AREA_DRAFT },
  twinId: { from: 'AREA vs. FLOC STRUCTURE COMPARISON' },
  displayName: { from: '__EMPTY' },
  properties: [
    { column: 'AREA vs. FLOC STRUCTURE COMPARISON', property: 'areaCode', coerce: { type: 'string' as const } },
    { column: '__EMPTY', property: 'description' },
    { column: '__EMPTY_1', property: 'processCategory' },
  ],
  relationships: [
    { name: 'mappedFloc', direction: 'out' as const, otherEnd: { fromColumn: '__matchedL3' } },
    { name: 'mappedFloc', direction: 'out' as const, otherEnd: { fromColumn: '__EMPTY_6' } },
  ],
};

/** Passthrough extract — "first non-empty of these columns", the runner's `||`. */
const FIRST_NON_EMPTY = { pattern: '^(.*)$', group: 1 };

function acmeplantCampaign(): CampaignInput {
  return {
    kind: 'campaign',
    version: 1,
    name: 'AcmePlant SAP + fleet master data',
    // Order matters: the server SKIPS relationships whose target twin doesn't
    // exist yet. Concentrator first (self-contained), then areas+tags
    // (mappedFloc → concentrator flocs), then mine (contains ← Area twins),
    // then fleet.
    steps: [
      {
        name: 'concentrator-floc-tree',
        source: 'concentrator',
        spec: {
          version: 1,
          options: OPTIONS,
          derivedColumns: [
            {
              sheet: 'IH06 - Create List',
              name: '__system',
              from: ['Description', 'Functional Loc.'],
              keywordRules: [...DESC_RULES, { pattern: '^7002\\.(1|2)', value: 'ProcessEquipment' }],
            },
          ],
          entities: [
            {
              // ONE entity replaces the runner's 14 (base + 13 `where equals`)
              sheet: 'IH06 - Create List',
              target: {
                mode: 'proposeNewByColumn',
                column: '__system',
                drafts: systemDrafts,
                defaultDraft: FLOC_DRAFT,
              },
              twinId: { from: 'Functional Loc.' },
              displayName: { from: 'Description' },
              properties: [...FLOC_PROPS, { column: 'Level', property: 'level', coerce: { type: 'integer' as const } }],
              relationships: [
                {
                  name: 'contains',
                  direction: 'in',
                  otherEnd: { fromColumn: 'Functional Loc.', parentDelimiter: '.' },
                },
              ],
            },
          ],
        },
      },
      {
        name: 'tags-and-areas',
        source: 'concentrator',
        spec: {
          version: 1,
          options: OPTIONS,
          derivedColumns: [
            {
              sheet: 'Area-Floc Comparison',
              name: '__isArea',
              from: 'AREA vs. FLOC STRUCTURE COMPARISON',
              regexExtract: { pattern: '^(\\d{5})$', group: 1 },
            },
            {
              sheet: 'Area-Floc Comparison',
              name: '__matchedL3',
              from: ['__EMPTY_4', '__EMPTY_2'],
              regexExtract: FIRST_NON_EMPTY,
            },
          ],
          entities: [
            {
              // the area twins, hung under the EXISTING AREA_* geometry twins
              sheet: 'Tags as of May 26',
              where: [{ column: 'Area Code', op: 'notEmpty' }],
              target: { mode: 'proposeNew', draft: AREA_DRAFT },
              twinId: { from: 'Area Code' },
              displayName: { from: 'Description' },
              properties: [
                { column: 'Area Code', property: 'areaCode', coerce: { type: 'string' } },
                { column: 'Description', property: 'description' },
              ],
              relationships: [
                {
                  name: 'contains',
                  direction: 'in',
                  otherEnd: {
                    fromColumn: 'Area Code',
                    template: 'geometry.process_area_layout.process_area.AREA_{value}',
                  },
                },
              ],
            },
            AREA_FLOC_ENTITY,
            {
              sheet: 'Tags as of May 26',
              where: [
                { column: 'Asset - Name/Tag', op: 'notEmpty' },
                { column: 'Asset - Name/Tag', op: 'notEquals', value: '2' },
              ],
              target: {
                mode: 'proposeNewByColumn',
                column: 'Asset - Discipline',
                drafts: tagDrafts,
                defaultDraft: TAG_DRAFT,
              },
              twinId: { from: 'Asset - Name/Tag' },
              displayName: { from: 'Asset - Service' },
              properties: [
                { column: 'Asset - Name/Tag', property: 'tag' },
                { column: 'Asset - Discipline', property: 'discipline' },
                { column: 'Area', property: 'areaCode', coerce: { type: 'string' } },
              ],
              relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Area' } }],
            },
          ],
        },
      },
      {
        // Standalone replay of the area second pass. OPT-IN: mid-campaign its
        // entity already ran inside tags-and-areas, and under the old
        // UpdateExisting re-upserting the areas afterwards wiped their 7,699
        // outgoing tag links. Kept as the named repair step it always was.
        name: 'area-fix',
        source: 'concentrator',
        optIn: true,
        spec: {
          version: 1,
          options: OPTIONS,
          derivedColumns: [
            {
              sheet: 'Area-Floc Comparison',
              name: '__isArea',
              from: 'AREA vs. FLOC STRUCTURE COMPARISON',
              regexExtract: { pattern: '^(\\d{5})$', group: 1 },
            },
            {
              sheet: 'Area-Floc Comparison',
              name: '__matchedL3',
              from: ['__EMPTY_4', '__EMPTY_2'],
              regexExtract: FIRST_NON_EMPTY,
            },
          ],
          entities: [AREA_FLOC_ENTITY],
        },
      },
      {
        name: 'mine-floc-tree',
        source: 'mine',
        spec: {
          version: 1,
          options: OPTIONS,
          derivedColumns: [
            {
              // SAP code table first, description keywords second — exactly the
              // runner's `OT_SYSTEM[ot] ?? descSystem(desc)`
              sheet: 'Sheet1',
              name: '__system',
              from: ['Object Type', 'Description'],
              map: OT_SYSTEM,
              keywordRules: DESC_RULES,
            },
            {
              // a tag number embedded in free text names the Area twin
              sheet: 'Sheet1',
              name: '__areaCode',
              from: 'Description',
              regexExtract: { pattern: '\\b(\\d{5})-[A-Z]{2,4}-\\d+', group: 1 },
            },
          ],
          entities: [
            {
              sheet: 'Sheet1',
              target: {
                mode: 'proposeNewByColumn',
                column: '__system',
                drafts: systemDrafts,
                defaultDraft: FLOC_DRAFT,
              },
              twinId: { from: 'Functional Loc.' },
              displayName: { from: 'Description' },
              properties: [
                ...FLOC_PROPS,
                { column: 'Object Type', property: 'objectType' },
                { column: 'Cost Center', property: 'costCenter', coerce: { type: 'string' } },
              ],
              relationships: [
                { name: 'contains', direction: 'in', otherEnd: { fromColumn: 'SupFunctLoc.' } },
                { name: 'contains', direction: 'in', otherEnd: { fromColumn: '__areaCode' } },
              ],
            },
          ],
        },
      },
      {
        name: 'mobile-fleet',
        source: 'fleet',
        spec: {
          version: 1,
          options: OPTIONS,
          entities: [
            {
              // ONE root grouping twin, so the fleet isn't 100 orphans: the
              // constant column below is a single distinct value, so
              // `derivedFrom` mints exactly one row.
              sheet: '__fleet_root',
              derivedFrom: { sheet: 'Data', column: 'Root' },
              constantColumn: { name: 'Name', value: 'Underground Mobile Fleet' },
              target: { mode: 'proposeNew', draft: FLEET_GROUP_DRAFT },
              twinId: { from: 'Root', transform: 'none' },
              displayName: { from: 'Name' },
            },
            {
              // one group per delivery package, hung under the root
              sheet: '__fleet_packages',
              derivedFrom: { sheet: 'Data', column: 'Package' },
              constantColumn: { name: 'Root', value: 'underground-fleet' },
              target: { mode: 'proposeNew', draft: FLEET_GROUP_DRAFT },
              twinId: { from: 'Package' },
              displayName: { from: 'Package' },
              relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Root' } }],
            },
            {
              sheet: 'Data',
              where: [{ column: 'Asset ID', op: 'notContains', value: 'XXX' }],
              // the `Root: underground-fleet` constant the root entity derives from
              constantColumn: { name: 'Root', value: 'underground-fleet' },
              target: { mode: 'proposeNew', draft: MOBILE_DRAFT },
              twinId: { from: 'Asset ID' },
              displayName: { from: '__EMPTY' },
              properties: [
                { column: 'Asset ID', property: 'assetId' },
                { column: 'OEM', property: 'oem' },
                { column: 'Package', property: 'package' },
              ],
              relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Package' } }],
            },
          ],
        },
      },
    ],
    postSteps: ['relink'],
  };
}

/** miniatures of the three real workbooks — same sheets, same column names */
const ACMEPLANT_SOURCES = {
  concentrator: source('07 April 2026 FLOC List - Concentrator Development.xlsx', [
    {
      name: 'IH06 - Create List',
      columns: ['Functional Loc.', 'Description', 'Level'],
      rows: [
        { 'Functional Loc.': '7002', Description: 'Concentrator', Level: 1 },
        { 'Functional Loc.': '7002.01', Description: 'Reagent Circuit', Level: 2 },
        { 'Functional Loc.': '7002.01.02', Description: 'Flotation Pump House', Level: 3 },
      ],
    },
    {
      name: 'Tags as of May 26',
      columns: ['Asset - Name/Tag', 'Asset - Discipline', 'Asset - Service', 'Area', 'Area Code', 'Description'],
      rows: [
        {
          'Asset - Name/Tag': '10100-PU-001',
          'Asset - Discipline': 'MECH',
          'Asset - Service': 'Mill discharge pump',
          Area: '10100',
          'Area Code': '10100',
          Description: 'Grinding',
        },
        {
          'Asset - Name/Tag': '10300-INST-002',
          'Asset - Discipline': 'INST',
          'Asset - Service': 'Level transmitter',
          Area: '10300',
          'Area Code': '10300',
          Description: 'Flotation',
        },
      ],
    },
    {
      name: 'Area-Floc Comparison',
      columns: ['AREA vs. FLOC STRUCTURE COMPARISON', '__EMPTY', '__EMPTY_1', '__EMPTY_2', '__EMPTY_4', '__EMPTY_6'],
      rows: [
        // the sheet's own header/junk row — filtered by the shape check
        { 'AREA vs. FLOC STRUCTURE COMPARISON': 'AREA', __EMPTY: 'DESCRIPTION' },
        {
          'AREA vs. FLOC STRUCTURE COMPARISON': '10100',
          __EMPTY: 'Grinding',
          __EMPTY_1: 'Comminution',
          __EMPTY_2: '7002',
          __EMPTY_4: '7002.01',
          __EMPTY_6: '7002.01.02',
        },
        // parent-only area: no L3/L4 match, falls back to the L2 column
        {
          'AREA vs. FLOC STRUCTURE COMPARISON': '10300',
          __EMPTY: 'Flotation',
          __EMPTY_1: 'Concentration',
          __EMPTY_2: '7002',
        },
      ],
    },
  ]),
  mine: source('AcmePlant - Asset Hierarchy Functional Locations.xlsx', [
    {
      name: 'Sheet1',
      columns: ['Functional Loc.', 'Description', 'Object Type', 'SupFunctLoc.', 'Cost Center'],
      rows: [
        { 'Functional Loc.': 'ACMEPLANT', Description: 'AcmePlant', 'Object Type': '', 'SupFunctLoc.': '' },
        {
          'Functional Loc.': 'ACMEPLANT-PW-01',
          Description: 'Main Substation 10100-EL-001',
          'Object Type': 'PWTR',
          'SupFunctLoc.': 'ACMEPLANT',
          'Cost Center': 4711,
        },
        {
          'Functional Loc.': 'ACMEPLANT-UT-01',
          Description: 'Air Compressors',
          'Object Type': 'NAVX',
          'SupFunctLoc.': 'ACMEPLANT',
        },
      ],
    },
  ]),
  fleet: source('Shipping Register Schedule 7_V02_Combined Fleet.xlsx', [
    {
      name: 'Data',
      columns: ['Asset ID', '__EMPTY', 'OEM', 'Package'],
      rows: [
        { 'Asset ID': 'LHD-001', __EMPTY: 'Loader 1', OEM: 'Sandvik', Package: 'Package A' },
        { 'Asset ID': 'TRK-002', __EMPTY: 'Truck 2', OEM: 'Epiroc', Package: 'Package B' },
        { 'Asset ID': 'ID-XXX', __EMPTY: 'placeholder', OEM: '', Package: 'Package A' },
      ],
    },
  ]),
};

test('the AcmePlant campaign is one valid campaign document', () => {
  const parsed = CampaignSchema.parse(acmeplantCampaign());
  assert.deepEqual(
    parsed.steps.map((s) => s.name),
    ['concentrator-floc-tree', 'tags-and-areas', 'area-fix', 'mine-floc-tree', 'mobile-fleet'],
  );
  assert.deepEqual(parsed.postSteps, ['relink']);
  assert.deepEqual(
    parsed.steps.filter((s) => s.optIn).map((s) => s.name),
    ['area-fix'],
  );
  // …and it survives the round trip through import_template.spec_json
  assert.deepEqual(CampaignSchema.parse(JSON.parse(JSON.stringify(parsed))), parsed);
});

test('the AcmePlant campaign runs end to end', async () => {
  const c = capture([]);
  const context = {
    models: [],
    // the geometry twins that already exist in the project
    existingTwinIds: new Set([
      'geometry.process_area_layout.process_area.AREA_10100',
      'geometry.process_area_layout.process_area.AREA_10300',
    ]),
  };
  const result = await runCampaign(acmeplantCampaign(), c.cb, {
    sources: ACMEPLANT_SOURCES,
    context,
  });

  assert.deepEqual(
    result.steps.map((s) => [s.name, s.status]),
    [
      ['concentrator-floc-tree', 'applied'],
      ['tags-and-areas', 'applied'],
      ['area-fix', 'skipped'],
      ['mine-floc-tree', 'applied'],
      ['mobile-fleet', 'applied'],
    ],
  );
  // the area entity makes one twin per Area Code, and two codes are tag ids too
  assert.deepEqual(
    result.steps.flatMap((s) => s.report.specIssues),
    [
      {
        severity: 'warning',
        entity: 'Area-Floc Comparison',
        message:
          "Sheets 'Tags as of May 26' and 'Area-Floc Comparison' make the same 2 twins: their ids are the same. Each gets the columns of both, and where both set a value, 'Area-Floc Comparison' wins. Skip one sheet if it should not write to these twins.",
        sameTwins: { first: 'Tags as of May 26', second: 'Area-Floc Comparison', twins: 2 },
      },
    ],
  );

  const twins = new Map(c.twins().map((t) => [t.id, t.model]));
  const rels = c.rels();
  const hasRel = (sourceId: string, targetId: string, name = 'contains') =>
    rels.some((r) => r.sourceId === sourceId && r.targetId === targetId && r.name === name);

  // --- one entity, a whole model family (was 14 copy-pasted entities) -------
  assert.equal(twins.get('7002'), FLOC_BASE_DTMI, 'structural node keeps the base model');
  assert.equal(twins.get('7002.01'), systemDtmi('ProcessEquipment'), 'description keywords route');
  assert.equal(twins.get('7002.01.02'), systemDtmi('PumpingPiping'));
  assert.equal(twins.get('acmeplant-pw-01'), systemDtmi('ElectricalPower'), 'SAP Object Type routes');
  assert.equal(twins.get('acmeplant-ut-01'), systemDtmi('HvacAir'), 'unmapped code falls through to keywords');
  assert.equal(twins.get('10100-pu-001'), 'dtmi:acmeplant:tag:mech;1');
  assert.equal(twins.get('10300-inst-002'), 'dtmi:acmeplant:tag:inst;1');

  // --- hierarchy from a hierarchical code ----------------------------------
  assert.ok(hasRel('7002', '7002.01'), 'parentDelimiter builds the FLOC tree');
  assert.ok(hasRel('7002.01', '7002.01.02'));

  // --- CROSS-STEP + CROSS-FILE: mine rows hang off step 2's Area twins ------
  assert.ok(hasRel('acmeplant', 'acmeplant-pw-01'), 'SupFunctLoc parent, same file');
  assert.ok(hasRel('10100', 'acmeplant-pw-01'), 'area code dug out of free text, area twin from step 2');
  assert.ok(hasRel('10100', '10100-pu-001'), 'tags under their area');

  // --- pre-existing geometry twins are legal targets ------------------------
  assert.ok(hasRel('geometry.process_area_layout.process_area.AREA_10100', '10100'));

  // --- the messy comparison sheet: shape filter + first-non-empty fallback --
  assert.ok(hasRel('10100', '7002.01', 'mappedFloc'));
  assert.ok(hasRel('10300', '7002', 'mappedFloc'), 'L4 empty → falls back to the L2 column');
  assert.ok(!twins.has('area'), 'the sheet’s own header row is filtered out');

  // --- synthetic fleet sheets: derivedFrom + constantColumn ----------------
  assert.equal(twins.get('underground-fleet'), FLEET_GROUP_DRAFT['@id'], 'one root from a constant column');
  assert.ok(hasRel('underground-fleet', 'package-a') && hasRel('underground-fleet', 'package-b'));
  assert.ok(hasRel('package-a', 'lhd-001') && hasRel('package-b', 'trk-002'));
  assert.ok(!twins.has('id-xxx'), 'placeholder rows filtered');

  // --- the reconcile found nothing live and offered to rebuild everything ---
  assert.equal(result.relink?.missing, rels.length);
  assert.equal(result.relink?.added, rels.length);
});

test('the AcmePlant campaign is re-runnable: a second pass creates nothing new', async () => {
  const context = { models: [], existingTwinIds: new Set<string>() };
  const first = capture([]);
  await runCampaign(acmeplantCampaign(), first.cb, { sources: ACMEPLANT_SOURCES, context });

  // the same context now knows every twin the campaign made — a replay against
  // a live project must report overwrites, not creates
  const second = capture([]);
  const result = await runCampaign(acmeplantCampaign(), second.cb, {
    sources: ACMEPLANT_SOURCES,
    context,
  });
  const applied = result.steps.filter((s) => s.status === 'applied');
  assert.equal(
    applied.reduce((n, s) => n + s.report.counts.creates, 0),
    0,
  );
  assert.ok(applied.reduce((n, s) => n + s.report.counts.overwrites, 0) > 0);
  assert.deepEqual(
    second.receipts.map((r) => r.ids),
    applied.map(() => []),
  );
});
