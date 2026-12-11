/**
 * Regression: subscription table names must be server-side `sourceName`s.
 *
 * Newer bindings export `tables` keyed by camelCase accessor + deprecated
 * snake-case alias getters (same ref twice). Deriving subscribe SQL from
 * `Object.keys()` then produced `SELECT * FROM acrPushTokenEvent` — and a
 * subscribe batch fails WHOLE, so one bad name blinds the client to every
 * table in that module. This pins the fixed derivation against the REAL
 * generated bindings, old-style (core) and new-style (org).
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';

import { backoffAfterDisconnect, defaultTableNames, telemetryTableNamesWithoutValues, ConnectionManager } from './connection.js';
import { tables as telemetryTables } from './generated/telemetry/index.js';
import { TELEMETRY_TABLE_NAMES } from './telemetry-tables.js';
import { tables as coreTables } from './generated/core/index.js';
import { tables as multiplayerTables } from './generated/multiplayer/index.js';
import { tables as memoryTables } from './generated/memory/index.js';
import { tables as assetTables } from './generated/asset/index.js';

// Org is the only new-style (camelCase-accessor) binding set in this package,
// but it is not shipped everywhere this file runs — skip rather than fail the
// whole file at import time when the directory is absent.
const orgTables: Record<string, unknown> | null = await import('./generated/org/index.js').then(
  (m) => m.tables as Record<string, unknown>,
  () => null,
);

const SNAKE = /^[a-z0-9_]+$/;

test('org (new-style camelCase bindings): names are snake sourceNames, no alias duplicates', { skip: !orgTables }, () => {
  const names = defaultTableNames('org', orgTables!)!;
  assert.ok(names.length > 0);
  for (const n of names) assert.match(n, SNAKE, `not a server table name: ${n}`);
  assert.equal(new Set(names).size, names.length, 'alias duplicates leaked');
  assert.ok(names.includes('service_deployment'));
  assert.ok(!names.includes('serviceDeployment'));
});

test('org: web_app and web_app_domain stay out of the default batch', { skip: !orgTables }, () => {
  const names = defaultTableNames('org', orgTables!)!;
  assert.ok(names.includes('service_deployment'));
  assert.ok(!names.includes('web_app'));
  assert.ok(!names.includes('web_app_domain'));
});

test('core (old-style snake bindings): unchanged behavior', () => {
  const names = defaultTableNames('core', coreTables as Record<string, unknown>)!;
  assert.ok(names.includes('digital_twin'));
  for (const n of names) assert.match(n, SNAKE);
});

test('core: import_mapping_progress_event and saved_view stay out of the default batch', () => {
  const names = defaultTableNames('core', coreTables as Record<string, unknown>)!;
  assert.ok(names.includes('digital_twin'));
  assert.ok(!names.includes('import_mapping_progress_event'));
  assert.ok(!names.includes('saved_view'));
});

test('multiplayer: tts_cache exclusion still applies to sourceNames', () => {
  const names = defaultTableNames('multiplayer', multiplayerTables as Record<string, unknown>)!;
  assert.ok(!names.includes('tts_cache'));
});

test('multiplayer: my_scope_peers and my_scope_peer_apps stay out of the default batch', () => {
  const names = defaultTableNames('multiplayer', multiplayerTables as Record<string, unknown>)!;
  assert.ok(names.includes('presence_state'));
  assert.ok(!names.includes('my_scope_peers'));
  assert.ok(!names.includes('my_scope_peer_apps'));
});

test('memory: my_memory_files stays out of the default batch', () => {
  const names = defaultTableNames('memory', memoryTables as Record<string, unknown>)!;
  assert.ok(names.includes('my_handoff_bundles'));
  assert.ok(!names.includes('my_memory_files'));
});

test('asset: my_asset_import_settings stays out of the default batch', () => {
  const names = defaultTableNames('asset', assetTables as Record<string, unknown>)!;
  assert.ok(names.includes('my_asset_rendition'));
  assert.ok(!names.includes('my_asset_import_settings'));
});

// Regression: connect-then-instant-death loops used to reset the backoff on
// every "successful" connect, and the resulting reconnect storm tripped the
// gateway's rate limits.
test('backoff escalates on young deaths, resets only after a stable connection', () => {
  // Connect-then-die (1006 after 2s): escalate 1s → 2s → 4s → …
  let b = 1000;
  b = backoffAfterDisconnect(2000, b);
  assert.equal(b, 2000);
  b = backoffAfterDisconnect(2000, b);
  assert.equal(b, 4000);
  // Never-connected (undefined aliveMs): also escalates.
  assert.equal(backoffAfterDisconnect(undefined, 4000), 8000);
  // A connection that lived 30s+ earns the reset.
  assert.equal(backoffAfterDisconnect(30_000, 8000), 1000);
  // Cap at 30 min.
  assert.equal(backoffAfterDisconnect(100, 30 * 60 * 1000), 30 * 60 * 1000);
});

// The per-module subscription override (`stdbCoreTables` and friends). It existed
// for `core` only, which made it unusable in practice: a consumer blinded on
// telemetry/memory/multiplayer had no hatch, and AgentRunner never forwarded any
// of them anyway. A subscribe batch fails WHOLE, so narrowing the list is the
// client-side way out while the module gets republished.
test('every builtin honours its table override; omitting one keeps the full default', () => {
  const base = {
    stdbUri: 'ws://localhost:3000',
    stdbToken: 't',
    stdbCoreModule: 'c',
    stdbTelemetryModule: 't-db',
    stdbMemoryModule: 'm',
    stdbMultiplayerModule: 'mp',
  };
  const cm = new ConnectionManager({
    ...base,
    stdbCoreTables: ['digital_twin'],
    stdbTelemetryTables: [],
    stdbMultiplayerTables: ['presence_state'],
    // memory deliberately omitted → must fall back to every generated table.
  } as never);

  const configs = (cm as unknown as { moduleConfigs: { name: string; tableNames?: string[] }[] }).moduleConfigs;
  const byName = (n: string) => configs.find((c) => c.name === n)!;

  assert.deepEqual(byName('core').tableNames, ['digital_twin']);
  assert.deepEqual(byName('multiplayer').tableNames, ['presence_state']);
  // `[]` must survive as "subscribe to nothing" — a `??` on an empty array would
  // silently restore the full list, which is the opposite of what the caller asked.
  assert.deepEqual(byName('telemetry').tableNames, []);

  const memory = byName('memory').tableNames!;
  assert.ok(memory.length > 0, 'omitted module falls back to the generated default');
  for (const n of memory) assert.match(n, SNAKE);
});

test('the telemetry list without values keeps every other table and no value table', () => {
  const all = defaultTableNames('telemetry', telemetryTables)!;
  const lean = telemetryTableNamesWithoutValues();
  const values = new Set<string>(TELEMETRY_TABLE_NAMES);

  assert.deepEqual(
    lean.filter((t) => values.has(t)),
    [],
  );
  assert.deepEqual([...lean, ...TELEMETRY_TABLE_NAMES].sort(), [...all].sort());
  // What an agent still hears about without a tool call: the rules and their events.
  assert.ok(lean.includes('alert_rule') && lean.includes('alert_event'));
});
