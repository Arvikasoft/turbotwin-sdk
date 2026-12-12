/**
 * Unit tests for ReducerRegistry.call() name resolution.
 *
 * Regression: the earlier snake_case-tolerance fix taught
 * `getDetails` and the blocked-list check to normalize case AND underscores,
 * but the `toCamelCase(reducerName)` inside `call()` still used the RAW
 * caller string — so "add_twin" resolved to the "AddTwin" entry, then
 * dispatched to `conn.reducers["add_twin"]` and 404'd. The fix uses
 * `reducer.name` (canonical PascalCase from reducerDocs) so all three
 * accepted input shapes (PascalCase, camelCase, snake_case) reach the
 * right camelCase SDK method.
 *
 * Run: `npm test` inside packages/turbotwin-sdk.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { ReducerRegistry } from './reducer-registry.js';
import bugReportDocs from './reducer-docs/bugReportReducerDocs.json' with { type: 'json' };

/**
 * Build a fake `SpacetimeConnections`-shaped object with just the
 * `reducers` bag we need. The real type has ~15 other fields; casting
 * to `any` is fine here — `.call()` only touches `connections[module].reducers`.
 */
function mockConnections(module: string, methodName: string, capture: { called?: string; args?: unknown }) {
  return {
    [module]: {
      reducers: {
        [methodName]: (args: unknown) => {
          capture.called = methodName;
          capture.args = args;
          return Promise.resolve();
        },
      },
    },
  } as any;
}

test('call() resolves PascalCase input to the camelCase SDK method (already worked pre-fix)', async () => {
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('core', 'addTwin', capture);

  const result = await reg.call(conns, 'AddTwin', { twinData: { twinId: 't1', dtmi: 'dtmi:x;1' } });

  assert.equal(result.success, true, `expected success, got ${JSON.stringify(result)}`);
  assert.equal(result.reducer, 'AddTwin');
  assert.equal(result.module, 'core');
  assert.equal(capture.called, 'addTwin');
});

test('call() resolves snake_case input to the camelCase SDK method (regression: was 404 before fix)', async () => {
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('core', 'addTwin', capture);

  const result = await reg.call(conns, 'add_twin', { twinData: { twinId: 't1', dtmi: 'dtmi:x;1' } });

  assert.equal(result.success, true, `expected success for snake_case input, got ${JSON.stringify(result)}`);
  assert.equal(result.reducer, 'add_twin', 'reducer echo preserves what the caller sent');
  assert.equal(capture.called, 'addTwin', 'dispatch normalizes to canonical camelCase');
});

test('call() resolves camelCase input to the camelCase SDK method', async () => {
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('core', 'addTwin', capture);

  const result = await reg.call(conns, 'addTwin', { twinData: { twinId: 't1', dtmi: 'dtmi:x;1' } });

  assert.equal(result.success, true);
  assert.equal(capture.called, 'addTwin');
});

test('call() blocks snake_case input for blocked reducers', async () => {
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('core', 'deleteTwin', capture);

  const result = await reg.call(conns, 'delete_twin', { twinId: 't1' });

  assert.equal(result.success, false);
  assert.match(result.error ?? '', /blocked for safety/i);
  assert.equal(capture.called, undefined, 'blocked reducer must never dispatch');
});

// The memory tool derives the scope from the asker; call_reducer must not
// offer a second path where the model picks the scope to write.
test('call() refuses the memory-file reducers', async () => {
  const reg = new ReducerRegistry();
  for (const [name, method] of [
    ['write_memory_file', 'writeMemoryFile'],
    ['DeleteMemoryFile', 'deleteMemoryFile'],
    ['memory:erase_user_memory', 'eraseUserMemory'],
  ]) {
    const capture: { called?: string; args?: unknown } = {};
    const result = await reg.call(mockConnections('memory', method, capture), name, {});
    assert.equal(result.success, false, name);
    assert.match(result.error ?? '', /blocked for safety/i);
    assert.equal(capture.called, undefined, `${name} must never dispatch`);
  }
});

// Turbot runs every reducer with the asker's rights, so an org admin's chat
// must not be a way to let an agent act for users.
test("call() refuses the Services 'Acts for users' switch", async () => {
  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('org', 'setServiceActsForUsers', capture);
  const result = await new ReducerRegistry().call(conns, 'set_service_acts_for_users', { serviceId: 1, enabled: true });
  assert.equal(result.success, false);
  assert.match(result.error ?? '', /blocked for safety/i);
  assert.equal(capture.called, undefined, 'set_service_acts_for_users must never dispatch');
});

// A lower retention deletes history; agents and MCP read retention but never set it.
test('call() refuses the retention setters', async () => {
  const reg = new ReducerRegistry();
  for (const [name, method] of [
    ['set_project_retention', 'setProjectRetention'],
    ['org:set_org_retention', 'setOrgRetention'],
  ]) {
    const capture: { called?: string; args?: unknown } = {};
    const result = await reg.call(mockConnections('org', method, capture), name, {});
    assert.equal(result.success, false, name);
    assert.match(result.error ?? '', /blocked for safety/i);
    assert.equal(capture.called, undefined, `${name} must never dispatch`);
  }
});

test('call() returns an error for unknown reducer names', async () => {
  const reg = new ReducerRegistry();
  const conns = mockConnections('core', 'noop', {});

  const result = await reg.call(conns, 'ThisReducerDoesNotExist', {});

  assert.equal(result.success, false);
  assert.match(result.error ?? '', /not found/i);
});

test('call() refuses a name that is ambiguous across modules', async () => {
  // Heartbeat exists in BOTH connector and multiplayer. Without a module
  // qualifier the old first-match-wins would silently pick one; now it refuses.
  // The example is a name that stays agent-callable, so the test does not
  // depend on the blocked-reducer list.
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('connector', 'heartbeat', capture);

  const result = await reg.call(conns, 'heartbeat', {});

  assert.equal(result.success, false);
  assert.match(result.error ?? '', /ambiguous across modules/i);
  assert.equal(capture.called, undefined, 'ambiguous call must never dispatch');
});

test('call() resolves an ambiguous name when qualified with a module', async () => {
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('connector', 'heartbeat', capture);

  const result = await reg.call(conns, 'connector:heartbeat', {});

  assert.equal(result.success, true, `expected success, got ${JSON.stringify(result)}`);
  assert.equal(result.module, 'connector');
  assert.equal(capture.called, 'heartbeat', 'qualified call dispatches to the named module');
});

// ---------------------------------------------------------------------------
// The registry indexes the GENERATED bindings, not the hand-curated docs.
// Indexing only the docs left most telemetry reducers unreachable; create_alert_rule
// (no docs entry) answered `Reducer "create_alert_rule" not found`.
// ---------------------------------------------------------------------------
import { reducers as telemetryReducers } from './generated/telemetry/index.js';
import { reducers as coreReducers } from './generated/core/index.js';
import { DEFAULT_BLOCKED_REDUCERS } from './reducer-registry.js';

const norm = (s: string) => s.toLowerCase().replace(/_/g, '');

test('every generated (non-blocked) telemetry + core reducer is indexed', () => {
  const reg = new ReducerRegistry();
  const blocked = new Set([...DEFAULT_BLOCKED_REDUCERS].map(norm));
  for (const [module, generated] of [
    ['telemetry', telemetryReducers],
    ['core', coreReducers],
  ] as const) {
    // Per-module view: some names exist in several modules (getDetails is first-match).
    const indexed = new Set(Object.values(reg.listByModule(module).categories).flat().map(norm));
    for (const def of Object.values(generated as Record<string, { name: string }>)) {
      if (blocked.has(norm(def.name))) continue;
      assert.ok(indexed.has(norm(def.name)), `${module}.${def.name} missing from registry`);
    }
  }
});

test('a reducer with no docs entry dispatches via the bindings accessor with typed params', async () => {
  const reg = new ReducerRegistry();
  const details = reg.getDetails('create_alert_rule');
  assert.ok(details, 'create_alert_rule must be indexed from the bindings');
  assert.equal(details.paramDetails.projectId?.type, 'u32', 'param type derived from the AlgebraicType');
  assert.equal(details.paramDetails.twinId?.type, 'Option<String>');

  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('telemetry', 'createAlertRule', capture);
  const result = await reg.call(conns, 'create_alert_rule', { project_id: 1, stream_name: 's' });
  assert.equal(result.success, true, JSON.stringify(result));
  assert.equal(capture.called, 'createAlertRule');
});

test('docs overlay still decorates summaries when present', () => {
  const reg = new ReducerRegistry();
  const details = reg.getDetails('AddTwin');
  assert.ok(details);
  assert.match(details.summary, /twin/i);
  assert.equal(
    details.paramDetails.twinData?.type,
    '{ twinId: String, dtmi: String }',
    'docs say "TwinCreationData", which hides the fields',
  );
});

// ---------------------------------------------------------------------------
// Inverse guard. The registry indexes every generated reducer, so
// DEFAULT_BLOCKED_REDUCERS is the ONLY thing keeping internal, destructive and
// credential-bearing reducers off the agent surface. A denylist keyed by name
// fails open: rename a reducer server-side, or typo an entry here, and the
// name silently stops matching anything. Assert every blocked name still
// exists in some module's bindings so that shows up as a red test instead.
// ---------------------------------------------------------------------------
import { reducers as assetReducers } from './generated/asset/index.js';
import { reducers as bugReportReducers } from './generated/bugReport/index.js';
import { reducers as connectorReducers } from './generated/connector/index.js';
import { reducers as launcherReducers } from './generated/launcher/index.js';
import { reducers as memoryReducers } from './generated/memory/index.js';
import { reducers as multiplayerReducers } from './generated/multiplayer/index.js';
import { reducers as orgReducers } from './generated/org/index.js';
import { reducers as simulatorReducers } from './generated/simulator/index.js';

test('every blocked reducer name still exists in some module bindings', () => {
  const all = new Set<string>();
  for (const generated of [
    assetReducers,
    bugReportReducers,
    connectorReducers,
    coreReducers,
    launcherReducers,
    memoryReducers,
    multiplayerReducers,
    orgReducers,
    simulatorReducers,
    telemetryReducers,
  ]) {
    for (const def of Object.values(generated as Record<string, { name: string }>)) {
      all.add(norm(def.name));
    }
  }
  const orphans = [...DEFAULT_BLOCKED_REDUCERS, ...AGENT_BLOCKED_BULK_REDUCERS].filter((n) => !all.has(norm(n)));
  assert.deepEqual(
    orphans,
    [],
    `blocked names matching no generated reducer (renamed or mistyped — they block nothing): ${orphans.join(', ')}`,
  );
});

// ---------------------------------------------------------------------------
// Enum (sum-type) params. Before, coerceParamValue fell
// through for sum types and a bare variant name reached BSATN as a string →
// "Could not serialize sum type; unknown tag undefined". Every assertion below
// also runs the binding's real serializer, so "coerced" means "serializes".
// ---------------------------------------------------------------------------
import { AlgebraicType, BinaryWriter } from 'spacetimedb';

async function callAndSerialize(
  generated: Record<string, { accessorName: string; paramsType: unknown }>,
  module: string,
  accessor: string,
  params: Record<string, unknown>,
) {
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const result = await reg.call(mockConnections(module, accessor, capture), accessor, params);
  if (result.success) {
    const def = Object.values(generated).find((d) => d.accessorName === accessor)!;
    AlgebraicType.makeSerializer({ tag: 'Product', value: def.paramsType } as any)(new BinaryWriter(256), capture.args);
  }
  return { result, args: capture.args as Record<string, any> | undefined };
}

test('a string param the caller left out is sent as "" (SpacetimeDB 2.11 throws on undefined)', async () => {
  const { result, args } = await callAndSerialize(telemetryReducers, 'telemetry', 'sendTelemetryDoubleByStreamName', {
    stream_name: 's1',
    value: 1.5,
  });
  assert.equal(result.success, true, JSON.stringify(result));
  assert.equal(args?.description, '');
  assert.equal(args?.streamName, 's1');
});

test('enum: a bare variant name becomes { tag }', async () => {
  const { result, args } = await callAndSerialize(coreReducers, 'core', 'updateTwinLocationMode', {
    twin_id: 't1',
    new_mode: 'Static',
  });
  assert.equal(result.success, true, JSON.stringify(result));
  assert.deepEqual(args?.newMode, { tag: 'Static' });
});

test('enum: an already-tagged value passes through (unit and payload variants)', async () => {
  const unit = await callAndSerialize(coreReducers, 'core', 'updateTwinLocationMode', {
    twinId: 't1',
    newMode: { tag: 'Dynamic' },
  });
  assert.equal(unit.result.success, true, JSON.stringify(unit.result));
  assert.deepEqual(unit.args?.newMode, { tag: 'Dynamic' });

  const payload = await callAndSerialize(telemetryReducers, 'telemetry', 'setChannelSequenceOp', {
    channelId: 7,
    sequenceOp: { tag: 'Ewma', value: 0.5 },
  });
  assert.equal(payload.result.success, true, JSON.stringify(payload.result));
  assert.deepEqual(payload.args?.sequenceOp, { tag: 'Ewma', value: 0.5 });
});

test('enum: Option<enum> takes a bare variant and still accepts null', async () => {
  const { result, args } = await callAndSerialize(bugReportReducers, 'bugReport', 'triageBugReport', {
    reportId: 1,
    newKind: 'Bug',
    newPriority: null,
    newCategory: null,
    newStatus: undefined,
  });
  assert.equal(result.success, true, JSON.stringify(result));
  assert.deepEqual(args?.newKind, { tag: 'Bug' });
  assert.equal(args?.newPriority, null);
});

test('enum: Vec<enum> and plain enum params of a cascade rule', async () => {
  const { result, args } = await callAndSerialize(coreReducers, 'core', 'addRelationshipCascadeRule', {
    relationshipName: 'contains',
    triggerDtmi: null,
    direction: 'outgoing',
    triggers: ['Highlight', 'Select'],
    effect: 'Transparent',
    opacity: 0.3,
    useOverrideOpacity: false,
    overrideColor: { r: 1, g: 0, b: 0, a: 1 },
    useOverrideColor: false,
    maxDepth: 2,
  });
  assert.equal(result.success, true, JSON.stringify(result));
  assert.deepEqual(args?.direction, { tag: 'Outgoing' }, 'variant match is case-insensitive, emits the binding name');
  assert.deepEqual(args?.triggers, [{ tag: 'Highlight' }, { tag: 'Select' }]);
  assert.deepEqual(args?.effect, { tag: 'Transparent' });
});

test('enum: a struct holding an enum is coerced field by field', async () => {
  const { result, args } = await callAndSerialize(coreReducers, 'core', 'addTwinWithMetadata', {
    twinData: {
      twin_data: { twinId: 't1', dtmi: 'dtmi:x;1' },
      metadata: {
        location_mode: 'Static',
        geoLocationLatitude: 1,
        geoLocationLongitude: 2,
        geoLocationElevation: 0,
        orientationYaw: null,
        orientationPitch: null,
        orientationRoll: null,
        streamName: null,
      },
    },
  });
  assert.equal(result.success, true, JSON.stringify(result));
  assert.deepEqual(args?.twinData.metadata.locationMode, { tag: 'Static' });
  assert.deepEqual(args?.twinData.twinData, { twinId: 't1', dtmi: 'dtmi:x;1' });
});

test('enum: an unknown variant is a clear error and nothing dispatches', async () => {
  const reg = new ReducerRegistry();
  const capture: { called?: string; args?: unknown } = {};
  const result = await reg.call(mockConnections('core', 'updateTwinLocationMode', capture), 'UpdateTwinLocationMode', {
    twinId: 't1',
    newMode: 'Floating',
  });
  assert.equal(result.success, false);
  assert.match(result.error ?? '', /newMode.*unknown variant "Floating", expected one of Static \| Dynamic \| None/);
  assert.equal(capture.called, undefined);
});

test('enum: a bare name for a variant that carries a value says how to pass it', async () => {
  const reg = new ReducerRegistry();
  const result = await reg.call(mockConnections('telemetry', 'setChannelSequenceOp', {}), 'SetChannelSequenceOp', {
    channelId: 7,
    sequenceOp: 'Ewma',
  });
  assert.equal(result.success, false);
  assert.match(result.error ?? '', /"Ewma" carries a value/);

  // Tagged but without the value: it serialized NaN as the EWMA alpha.
  const capture: { called?: string } = {};
  const tagged = await reg.call(mockConnections('telemetry', 'setChannelSequenceOp', capture), 'SetChannelSequenceOp', {
    channelId: 7,
    sequenceOp: { tag: 'Ewma' },
  });
  assert.equal(tagged.success, false);
  assert.match(tagged.error ?? '', /"Ewma" carries a value/);
  assert.equal(capture.called, undefined);
});

test('get_reducer_info shows the variant list even when the docs overlay names the type', () => {
  const reg = new ReducerRegistry();
  const details = reg.getDetails('AddRelationshipCascadeRule');
  assert.ok(details);
  assert.equal(details.paramDetails.direction?.type, 'enum(All | Outgoing | Incoming | SelfOnly)', 'docs say "CascadeDirection"');
  assert.equal(details.paramDetails.triggers?.type, 'Vec<enum(Highlight | Select)>');
  // The docs description still lands next to the derived variant list.
  assert.match(details.paramDetails.direction?.description ?? '', /Outgoing: the trigger twin is the relationship's source/);
});

// ---------------------------------------------------------------------------
// EDIT-HISTORY-UNDO 2e step 1: the agent-only bulk-writer block. Agents union
// it into their blocked set; a plain registry (the MCP server) must not.
// ---------------------------------------------------------------------------
import { AGENT_BLOCKED_BULK_REDUCERS } from './reducer-registry.js';

test('a plain ReducerRegistry still indexes the agent-blocked bulk writers', () => {
  const reg = new ReducerRegistry();
  for (const name of AGENT_BLOCKED_BULK_REDUCERS) {
    assert.ok(reg.getDetails(name), `${name} must stay callable through MCP`);
  }
});

test('a registry blocking the bulk set refuses each, pointing at Import Studio only for what it covers', async () => {
  const reg = new ReducerRegistry({ blockedReducers: new Set([...DEFAULT_BLOCKED_REDUCERS, ...AGENT_BLOCKED_BULK_REDUCERS]) });
  for (const name of AGENT_BLOCKED_BULK_REDUCERS) {
    const result = await reg.call(mockConnections('core', 'noop', {}), name, {});
    assert.equal(result.success, false, name);
    assert.match(result.error ?? '', /bulk write/, name);
  }
  const importable = await reg.call(mockConnections('core', 'noop', {}), 'AddTwins', {});
  assert.match(importable.error ?? '', /Import Studio/);
  for (const name of ['RestoreDigitalTwin', 'ImportControlPoints']) {
    const result = await reg.call(mockConnections('core', 'noop', {}), name, {});
    assert.doesNotMatch(result.error ?? '', /Import Studio/, `${name}: Import Studio does not do this`);
  }
  const destructive = await reg.call(mockConnections('core', 'noop', {}), 'ClearAllData', {});
  assert.match(destructive.error ?? '', /Destructive operations are not allowed/);
});

// The MCP server and the Claude plugin file bugs through search_reducers →
// get_reducer_info → call_reducer on the bugReport module, and they ship these
// docs: keep submit_bug_report findable, and keep operator internals out.
test('the bugReport module serves caller docs: SubmitBugReport is findable and no doc names internals', () => {
  const reg = new ReducerRegistry();
  const hit = reg.search('bug report', 'bugReport').find((r) => r.name === 'SubmitBugReport');
  assert.ok(hit, 'search_reducers does not find SubmitBugReport in the bugReport module');
  assert.match(hit.summary, /^File a bug report/);
  assert.ok(hit.paramDetails.summary.description, 'SubmitBugReport.summary has no description');
  assert.equal(reg.getDetails('submit_bug_report')?.name, 'SubmitBugReport');

  const text = Object.entries(bugReportDocs.reducers).flatMap(([name, d]) => [
    `${name}: ${d.summary}`,
    ...Object.values(d.params as Record<string, { description: string }>).map((p) => `${name}: ${p.description}`),
  ]);
  const internal =
    /\b(house|stamps?|CI|broker|backfill|reconcile|registry|private key|private_key_pem|webhook|service identity|platform account)\b|\.rs\b/i;
  assert.deepEqual(
    text.filter((t) => internal.test(t.slice(t.indexOf(': ') + 2))),
    [],
  );
});

// A struct param. get_reducer_info gave the docs name "LocalizableString" with
// no fields, so an agent sent a string, then { en: … }, and each call failed in
// the BSATN writer as "Cannot read properties of undefined (reading 'length')".
test('struct: get_reducer_info shows the fields, and a wrong shape is a clear error', async () => {
  const reg = new ReducerRegistry();
  const shape = '{ entries: Vec<{ key: String, value: String }> }';
  assert.equal(reg.getDetails('AddModelRelationship')?.paramDetails.displayName?.type, shape);

  const capture: { called?: string; args?: unknown } = {};
  const conns = mockConnections('core', 'addModelRelationship', capture);
  const asString = await reg.call(conns, 'AddModelRelationship', { displayName: 'Has inverter' });
  assert.equal(asString.error, `Invalid "displayName" for AddModelRelationship: expected an object ${shape}, got a string`);
  const asMap = await reg.call(conns, 'AddModelRelationship', { displayName: { en: 'Has inverter' } });
  assert.equal(
    asMap.error,
    `Invalid "displayName" for AddModelRelationship: missing field "entries", expected an object ${shape}`,
  );
  assert.equal(capture.called, undefined);

  const displayName = { entries: [{ key: 'en', value: 'Has inverter' }] };
  const ok = await reg.call(conns, 'AddModelRelationship', { displayName });
  assert.equal(ok.success, true, JSON.stringify(ok));
  assert.deepEqual((capture.args as { displayName: unknown }).displayName, displayName);
});

// A new project has only its Core database. A reducer call to a project
// module it lacks must not read as an outage; a missing core stays a plain refusal.
test('call() without the module connection: telemetry names both causes, core stays plain', async () => {
  const reg = new ReducerRegistry();
  const telemetry = await reg.call({} as any, 'acknowledge_alert_event', {});
  assert.equal(telemetry.success, false);
  assert.match(telemetry.error ?? '', /this project has no telemetry database/);
  assert.match(telemetry.error ?? '', /or its connection is down/);
  const core = await reg.call({} as any, 'add_twin', {});
  assert.equal(core.error, 'Module "core" is not connected');
});
