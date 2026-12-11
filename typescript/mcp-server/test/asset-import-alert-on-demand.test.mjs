/**
 * The asset, import, alert, computed-channel, rig, memory and bug-report tools
 * answer from an EMPTY cache: plain tables through one-off reads (a fake sql()),
 * views through McpToolDef.needs or an ensure inside the handler. With a full
 * cache they give the same answer. Two of them failed silently on an empty
 * cache before: delete_asset deleted a bound asset, and import_apply recorded a
 * run with no created ids, so import_undo_run undid nothing.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { onDemandTables } from '@turbotwin/sdk';
import { createAssetTools } from '../src/tools/asset-tools.ts';
import { createImportTools } from '../src/tools/import-tools.ts';
import { createAlertTools } from '../src/tools/alert-tools.ts';
import { createChannelTools } from '../src/tools/channel-tools.ts';
import { createRigTools } from '../src/tools/rig-tools.ts';
import { createMemoryTools } from '../src/tools/memory-tools.ts';
import { createBugReportTools } from '../src/tools/bug-report-tools.ts';
import { runTool } from '../src/tools/types.ts';
import { fakeConn, hexId } from './fake-conn.mjs';

const ME = hexId('aa');
const HOLE = 'dtmi:import:DrillHole;1';

const coreServer = () => ({
  twin_asset_binding: [
    { twinId: 'pump-1', assetSource: { tag: 'AssetModule' }, assetModuleAssetId: 42n },
    { twinId: 'pump-2', assetSource: { tag: 'AssetModule' }, assetModuleAssetId: 7n },
  ],
  model_asset_binding: [{ dtmi: 'dtmi:x:Pump;1', assetSource: { tag: 'AssetModule' }, assetModuleAssetId: 42n }],
  dtdl_interface: [{ dtmi: HOLE }],
  dtdl_property: [{ parentDtmi: HOLE, name: 'depth', parentRelationshipId: null, schema: { tag: 'Primitive', value: { tag: 'Double' } } }],
  dtdl_relationship: [],
  dtdl_inheritance_chain: [],
  dtdl_telemetry: [],
  dtdl_component: [],
  digital_twin: [{ twinId: 'dh-2', dtmi: HOLE }],
  import_template: [{ id: 1n, name: 'SAP', fingerprint: 'fp', updatedAt: 5n }],
  import_run: [
    { runId: 'r0', sourceName: 'old.csv', recordedAt: 1n, twinsCreated: 1, twinsUpdated: 0, relationships: 0, status: 'applied', createdIdsJson: '["x"]' },
    { runId: 'r1', sourceName: 'new.csv', recordedAt: 2n, twinsCreated: 2, twinsUpdated: 0, relationships: 0, status: 'applied', createdIdsJson: '["a","b"]' },
  ],
  model_dof_link: [
    { linkId: 1n, dtmi: 'dtmi:x:Truck;1', dofName: 'bed' },
    { linkId: 2n, dtmi: 'dtmi:x:Drill;1', dofName: 'mast' },
  ],
});

const at = (micros) => ({ __timestamp_micros_since_unix_epoch__: micros });
const telemetryServer = () => ({
  alert_rule: [
    {
      id: 1n,
      projectId: 3,
      name: 'Hot',
      description: '',
      streamName: 'kpi.temp',
      streamType: { tag: 'Double' },
      twinId: null,
      condition: { tag: 'ThresholdExceeds', value: 80 },
      severity: { tag: 'Warning' },
      enabled: true,
      lastState: { tag: 'Clear' },
    },
    { id: 2n, projectId: 4, name: 'Other', streamName: 's', streamType: { tag: 'Double' }, condition: { tag: 'ThresholdBelow', value: 1 }, enabled: true },
  ],
  alert_event: [
    { id: 10n, ruleId: 1n, projectId: 3, firedAt: at(1n), value: '81', resolvedAt: at(2n) },
    { id: 11n, ruleId: 1n, projectId: 3, firedAt: at(3n), value: '85', resolvedAt: null },
    { id: 12n, ruleId: 2n, projectId: 3, firedAt: at(4n), value: '0', resolvedAt: null },
    { id: 13n, ruleId: 2n, projectId: 4, firedAt: at(5n), value: '0', resolvedAt: null },
  ],
  computed_channel: [
    {
      id: 5n,
      projectId: 3,
      name: 'Avg temp',
      inputStreamName: 'temp',
      aggregate: { tag: 'Avg' },
      window: { tag: 'Min5' },
      outputStreamName: 'kpi.temp',
      enabled: true,
    },
    {
      id: 6n,
      projectId: 3,
      name: 'Max temp',
      inputStreamName: 'temp',
      aggregate: { tag: 'Max' },
      window: { tag: 'Min5' },
      outputStreamName: 'kpi.max',
      enabled: true,
    },
  ],
});

const assetServer = {
  my_asset: [{ assetId: 42n, scope: 'proj-a' }],
  my_asset_ingestion_requests: [
    { requestId: 9n, status: { tag: 'Building' }, progressStage: 'bake', progressPct: 40, operation: 'lod_bake', format: 'glb', assetId: 42n },
  ],
  my_asset_file: [],
};

/** A ctx over fake connections; `cached` fills the cache (every table subscribed), else it starts empty (the small standing set). */
function makeCtx({ cached, core = {}, telemetry = {}, asset = {}, memory = {}, bugReport = {} } = {}) {
  const calls = [];
  const record =
    (name, fn = () => {}) =>
    async (args) => (calls.push([name, args]), fn(args));
  const ctx = {
    // With a full cache the standing subscription holds every table, else none.
    connectionManager: { isTableCached: () => !!cached },
    connections: {
      core: fakeConn({ identity: ME, server: coreServer(), cached, ...core }),
      telemetry: fakeConn({
        identity: ME,
        server: telemetryServer(),
        cached,
        extra: {
          reducers: new Proxy({}, { get: (_t, k) => record(String(k)) }),
        },
        ...telemetry,
      }),
      asset: fakeConn({ identity: ME, server: assetServer, cached, ...asset }),
      memory: fakeConn({
        identity: ME,
        server: { my_handoff_bundles: [{ bundleId: 'b1', kind: 'incident', summary: 'pump 3 hot', targetOrg: 'org-a', status: { tag: 'Open' } }] },
        cached,
        ...memory,
      }),
      bugReport: fakeConn({ identity: ME, server: { my_bug_report_attachments: [] }, cached, ...bugReport }),
    },
  };
  ctx.onDemand = onDemandTables((m) => ctx.connections[m], { applyTimeoutMs: 100, warn: () => {} });
  const tools = [
    ...createAssetTools(ctx),
    ...createImportTools(ctx),
    ...createAlertTools(ctx),
    ...createChannelTools(ctx),
    ...createRigTools(ctx),
    ...createMemoryTools(ctx),
    ...createBugReportTools(ctx),
  ];
  const byName = Object.fromEntries(tools.map((t) => [t.name, t]));
  const run = async (name, args = {}) => (await runTool(ctx, byName[name], args)).content.map((c) => c.text).join('\n');
  return { ctx, run, calls };
}

/** The tool's answer with an empty cache, checked equal to its answer over the full cache. */
async function sameBothWays(name, args, opts = {}) {
  const empty = await makeCtx({ cached: false, ...opts }).run(name, args);
  const full = await makeCtx({ cached: true, ...opts }).run(name, args);
  assert.equal(empty, full, `${name} answers the same with an empty and a full cache`);
  return empty;
}

test('delete_asset refuses a bound asset with an empty cache, and deletes nothing', async () => {
  for (const cached of [false, true]) {
    const deleted = [];
    const { run } = makeCtx({ cached, asset: { extra: { procedures: { deleteAsset: async (a) => (deleted.push(a), '{"success":true,"data":{}}') } } } });
    const out = JSON.parse(await run('delete_asset', { asset_id: '42' }));
    assert.match(out.error, /still referenced; nothing was deleted/);
    assert.deepEqual(out.referenced_by, { twin_ids: ['pump-1'], model_dtmis: ['dtmi:x:Pump;1'] });
    assert.deepEqual(deleted, [], `cached=${cached}: the module's delete is never called`);
  }
});

test('delete_asset deletes an asset nothing points at', async () => {
  const deleted = [];
  const { run } = makeCtx({ asset: { extra: { procedures: { deleteAsset: async (a) => (deleted.push(a), '{"success":true,"data":{"versions":1}}') } } } });
  const out = JSON.parse(await run('delete_asset', { asset_id: '99' }));
  assert.deepEqual(out, { deleted: true, asset_id: '99', versions: 1 });
  assert.deepEqual(deleted, [{ assetId: 99n }]);
});

/** import_apply over an empty cache (or `opts`) whose graph reducer emits one warning. */
function applyCtx(opts) {
  const c = makeCtx(opts);
  const core = c.ctx.connections.core;
  const calls = [];
  core.reducers = {
    importDtdlGraphFromJsonWithStringModes: async () => {
      // The server emits the warning while the apply runs; it reaches only an applied subscription.
      core.emit('import_warning', { kind: 'skip', message: 'row 3: no model' });
      calls.push(['graph', core.live.get('import_warning') ?? 0]);
    },
    recordImportRun: async (args) => calls.push(['receipt', args]),
  };
  return { ...c, core, calls };
}

const applyArgs = {
  name: 'holes.csv',
  content: 'hole_id,depth\nDH-1,90\nDH-2,45\n',
  spec: {
    version: 1,
    options: { conflictMode: 'MergeExisting' },
    entities: [
      {
        sheet: 'holes',
        target: { mode: 'existing', dtmi: HOLE },
        twinId: { from: 'hole_id' },
        properties: [{ column: 'depth', property: 'depth', coerce: { type: 'double' } }],
      },
    ],
  },
};

// Fails on the old created-ids filter alone (the twins checked against the cache, not read back):
// with the one-off validation kept, the receipt then lists [] instead of ['dh-1'].
test('import_apply with an empty cache records the twins it created, so the run can be undone', async () => {
  for (const cached of [false, true]) {
    const core = fakeConn({ identity: ME, server: coreServer(), cached });
    const calls = [];
    core.reducers = {
      importDtdlGraphFromJsonWithStringModes: async () => {
        core.server.digital_twin.push({ twinId: 'dh-1', dtmi: HOLE });
        calls.push('graph');
      },
      recordImportRun: async (args) => calls.push(args),
    };
    const apply = createImportTools({ connections: { core }, connectionManager: { isTableCached: () => cached } }).find((t) => t.name === 'import_apply');
    const out = JSON.parse((await apply.handler(applyArgs)).content[0].text);
    assert.equal(out.applied, true);
    const receipt = calls.find((c) => typeof c === 'object');
    assert.deepEqual(JSON.parse(receipt.createdIdsJson), ['dh-1'], `cached=${cached}: dh-1 was created, dh-2 existed`);
    assert.equal(receipt.twinsCreated, 1);
    assert.ok(
      core.queries.some((q) => q === "SELECT * FROM digital_twin WHERE twin_id = 'dh-1'"),
      'the created ids are read back by id',
    );
  }
});

test('import_apply subscribes import_warning before the apply, lists its warnings, and releases it after', async () => {
  const { core, calls, run } = applyCtx();
  const out = JSON.parse(await run('import_apply', applyArgs));
  assert.equal(calls[0][0], 'graph');
  assert.equal(calls[0][1], 1, 'the import_warning subscription is applied while the graph reducer runs');
  assert.deepEqual(out.serverWarnings, [{ kind: 'skip', message: 'row 3: no model' }]);
  assert.equal(out.serverWarningsNote, undefined);
  assert.equal(core.live.get('import_warning'), 0, 'released after the apply');
  assert.ok(core.subscribed.includes('import_warning'));
});

test('import_apply over a standing import_warning subscription lists each warning once', async () => {
  const { core, calls, run } = applyCtx({ cached: true });
  core.live.set('import_warning', 1); // the standing subscription: a second one would deliver each warning twice
  const out = JSON.parse(await run('import_apply', applyArgs));
  assert.equal(calls[0][0], 'graph');
  assert.deepEqual(out.serverWarnings, [{ kind: 'skip', message: 'row 3: no model' }]);
  assert.equal(out.serverWarningsOmitted, 0);
  assert.ok(!core.subscribed.includes('import_warning'), 'no second subscription');
});

test('import_apply refuses when the validation read fails, and applies nothing', async () => {
  const { core, calls, run } = applyCtx();
  core.sql = async () => {
    throw new Error('connection closed (1006)');
  };
  await assert.rejects(run('import_apply', applyArgs), /1006/);
  assert.deepEqual(calls, [], 'no reducer ran: without the models the run would record no created twins');
});

test('import_apply says so when import_warning cannot be subscribed', async () => {
  const c = makeCtx({ core: { refuse: ['import_warning'] } });
  c.ctx.connections.core.reducers = { importDtdlGraphFromJsonWithStringModes: async () => {} };
  const out = JSON.parse(await c.run('import_apply', applyArgs));
  assert.equal(out.applied, true);
  assert.match(out.serverWarningsNote, /could not be subscribed/);
});

test('import_validate and import_analyze_source read the project models one-off', async () => {
  const validate = JSON.parse(await sameBothWays('import_validate', applyArgs));
  assert.equal(validate.ok, true);
  const analyze = JSON.parse(await sameBothWays('import_analyze_source', { name: 'holes.csv', content: applyArgs.content }));
  assert.deepEqual(
    analyze.projectModels.map((m) => m.dtmi),
    [HOLE],
  );
  const c = makeCtx();
  await c.run('import_analyze_source', { name: 'holes.csv', content: applyArgs.content });
  assert.ok(!c.ctx.connections.core.queries.some((q) => /digital_twin/.test(q)), 'analyze reads no twins');
});

test('import_list_templates answers from an empty cache what it answered over the full cache', async () => {
  const out = JSON.parse(await sameBothWays('import_list_templates', {}));
  assert.deepEqual(out.templates, [{ id: 1, name: 'SAP', fingerprint: 'fp', updatedAt: '5' }]);
  assert.deepEqual(
    out.recentRuns.map((r) => r.runId),
    ['r0', 'r1'],
  );
});

test('import_undo_run reads the run back one-off by its id', async () => {
  const { ctx, run } = makeCtx();
  const core = ctx.connections.core;
  core.reducers = {
    undoImportRun: async ({ runId }) => {
      // the server row changes; the empty cache never sees it
      Object.assign(
        core.server.import_run.find((r) => r.runId === runId),
        { status: 'undone', undoDeleted: 2, undoSkipped: 0 },
      );
    },
  };
  const out = JSON.parse(await run('import_undo_run', { runId: 'r1' }));
  assert.equal(out.status, 'undone');
  assert.equal(out.deleted, 2);
  assert.ok(core.queries.includes("SELECT * FROM import_run WHERE run_id = 'r1'"));
});

test('list_alert_rules and list_alert_events answer from an empty cache, filtered in the query', async () => {
  const rules = JSON.parse(await sameBothWays('list_alert_rules', { projectId: 3 }));
  assert.deepEqual(
    rules.rules.map((r) => [r.id, r.condition]),
    [['1', 'value > 80']],
  );
  const events = JSON.parse(await sameBothWays('list_alert_events', { projectId: 3, ruleId: '1', unresolvedOnly: true }));
  assert.deepEqual(
    events.events.map((e) => e.id),
    ['11'],
  );
  const all = JSON.parse(await sameBothWays('list_alert_events', { projectId: 3 }));
  assert.deepEqual(
    all.events.map((e) => e.id),
    ['12', '11', '10'],
  );
  const c = makeCtx();
  await c.run('list_alert_events', { projectId: 3, ruleId: '1' });
  assert.deepEqual(c.ctx.connections.telemetry.queries, ['SELECT * FROM alert_event WHERE project_id = 3 AND rule_id = 1']);
});

test('the alert rule writers find the rule one-off by id', async () => {
  assert.equal(
    await sameBothWays('set_alert_condition', { ruleId: '1', condition: { kind: 'threshold_exceeds', threshold: 80 } }),
    'Alert rule "Hot" condition is already value > 80 — no change made.',
  );
  assert.equal(await sameBothWays('delete_alert_rule', { ruleId: '9' }), 'Alert rule 9 not found.');
  assert.equal(await sameBothWays('delete_alert_rule', { ruleId: 'x' }), 'Alert rule x not found.');
  const c = makeCtx();
  assert.equal(await c.run('set_alert_rule_enabled', { ruleId: '1', enabled: false }), 'Alert rule "Hot" disabled.');
  assert.deepEqual(c.calls, [['toggleAlertRule', { ruleId: 1n, enabled: false }]]);
  assert.deepEqual(c.ctx.connections.telemetry.queries, ['SELECT * FROM alert_rule WHERE id = 1']);
  assert.equal(await sameBothWays('add_alert_target', { ruleId: '1', destination: 'https://h.example/x' }), 'Webhook target added to alert rule "Hot".');
});

test('list_alert_targets calls its reducer only once the event subscription applied', async () => {
  const { ctx, run } = makeCtx();
  const tel = ctx.connections.telemetry;
  // The event row reaches only an applied subscription (fakeConn emit): an early call loses it.
  tel.reducers = {
    listAlertTargets: async ({ requestId }) => tel.emit('alert_target_list_event', { requestId, success: true, payload: '[{"kind":"Webhook"}]' }),
  };
  const out = await Promise.race([run('list_alert_targets', {}), new Promise((r) => setTimeout(() => r('timed out'), 500))]);
  assert.deepEqual(JSON.parse(out), { totalCount: 1, targets: [{ kind: 'Webhook' }] });
});

test('the computed-channel tools answer from an empty cache what they answered over the full cache', async () => {
  const list = JSON.parse(await sameBothWays('list_computed_channels', {}));
  assert.deepEqual(
    list.channels.map((c) => c.id),
    ['5', '6'],
  );
  const del = await sameBothWays('delete_computed_channel', { outputStreamName: 'kpi.temp' });
  assert.match(del, /^Computed channel "Avg temp" deleted\..* WARNING: 1 alert rule\(s\) still watch that output stream .*"Hot"/);
  assert.equal(
    await sameBothWays('set_computed_channel_function', { channelId: '6', sequenceOp: 'None' }),
    'Updated channel "Max temp" (output "kpi.max"): sequenceOp=None. Accumulation/sequence state reset; the corrected value emits when the current window closes.',
  );
  assert.match(await sameBothWays('delete_computed_channel', { channelId: '99' }), /^Channel not found/);
});

test('list_model_dof_links answers from an empty cache, filtered by dtmi in the query', async () => {
  const one = await sameBothWays('list_model_dof_links', { dtmi: 'dtmi:x:Truck;1' });
  assert.deepEqual(
    JSON.parse(one).map((r) => r.dofName),
    ['bed'],
  );
  assert.equal(JSON.parse(await sameBothWays('list_model_dof_links', {})).length, 2);
  const c = makeCtx();
  await c.run('list_model_dof_links', { dtmi: 'dtmi:x:Truck;1' });
  assert.deepEqual(c.ctx.connections.core.queries, ["SELECT * FROM model_dof_link WHERE dtmi = 'dtmi:x:Truck;1'"]);
});

test('get_handoff_bundle and ingestion_status subscribe their view before they read it', async () => {
  const bundle = await sameBothWays('get_handoff_bundle', { bundleId: 'b1' });
  assert.match(bundle, /^Handoff bundle b1 \[incident\]/);
  const status = JSON.parse(await sameBothWays('ingestion_status', { request_id: '9' }));
  assert.equal(status.status, 'Building');
  assert.equal(status.progress_pct, 40);
  const c = makeCtx({ asset: { refuse: ['my_asset_ingestion_requests'] } });
  assert.match(await c.run('ingestion_status', { request_id: '9' }), /^Note: not loaded: asset my_asset_ingestion_requests \(could not be subscribed\)/);
});

test('request_ingestion takes the asset scope from the my_asset view it subscribes', async () => {
  const sent = [];
  const procedures = { requestAssetIngestion: async (a) => (sent.push(a), '{"success":true,"data":{}}') };
  const out = JSON.parse(
    await makeCtx({ asset: { extra: { procedures } } }).run('request_ingestion', { asset_id: '42', rendition_id: '1', operation: 'lod_bake' }),
  );
  assert.equal(out.queued, true);
  assert.equal(sent[0].scope, 'proj-a');
});

test('download_asset of a pinned version and upload_asset of a new version refuse when their view does not load', async () => {
  const c = makeCtx({ asset: { refuse: ['my_asset_file', 'my_asset_rendition'] } });
  assert.match(
    JSON.parse(await c.run('download_asset', { asset_id: '42', version_id: '5' })).error,
    /not loaded: asset my_asset_file.*Nothing was downloaded\.$/,
  );
  const file = new URL(import.meta.url).pathname;
  assert.match(
    JSON.parse(await c.run('upload_asset', { path: file, asset_id: '42', format: 'glb' })).error,
    /not loaded: asset my_asset_rendition.*Nothing was uploaded\.$/,
  );
  assert.deepEqual(c.ctx.connections.asset.subscribed, ['my_asset_file', 'my_asset_rendition']);
});

test('attach_bug_report_image picks a free slot only from an attachments view that loaded', async () => {
  const c = makeCtx({ bugReport: { refuse: ['my_bug_report_attachments'] } });
  const file = new URL(import.meta.url).pathname;
  assert.match(
    await c.run('attach_bug_report_image', { report_id: '7', file_path: file }),
    /^attach_bug_report_image failed: Note: not loaded: bugReport my_bug_report_attachments .*Pass image_index/,
  );
});
