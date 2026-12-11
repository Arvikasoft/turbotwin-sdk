/**
 * Twin display-name resolution.
 *
 * Pins the resolution chain: configured `display_name_property` wins over
 * `displayName`, which wins over `name`; empty values fall through; missing
 * tables and missing config degrade to the twin-id fallback, never throw.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  DISPLAY_NAME_PROPERTY_KEY,
  displayNameCandidates,
  buildTwinDisplayNameMap,
  resolveTwinDisplayName,
  type TwinNamesDbLike,
} from './twin-names';

function db(opts: {
  config?: string;
  props?: Array<{ twinId: string; name: string; propertyId: number }>;
  values?: Array<{ propertyId: number; value: string }>;
  omitTables?: boolean;
}): TwinNamesDbLike {
  if (opts.omitTables) return {};
  return {
    system_config: {
      iter: () => (opts.config === undefined ? [] : [{ configKey: DISPLAY_NAME_PROPERTY_KEY, configValue: opts.config }]),
    },
    twin_property: { iter: () => opts.props ?? [] },
    primitive_property_string: { iter: () => opts.values ?? [] },
  };
}

test('candidates: default chain without config', () => {
  assert.deepEqual(displayNameCandidates(db({})), ['displayName', 'name']);
});

test('candidates: configured key goes first, deduped, trimmed', () => {
  assert.deepEqual(displayNameCandidates(db({ config: ' tag ' })), ['tag', 'displayName', 'name']);
  assert.deepEqual(displayNameCandidates(db({ config: 'name' })), ['name', 'displayName']);
  assert.deepEqual(displayNameCandidates(db({ config: '  ' })), ['displayName', 'name']);
});

test('resolve: configured property beats displayName beats name', () => {
  const d = db({
    config: 'tag',
    props: [
      { twinId: 't1', name: 'name', propertyId: 1 },
      { twinId: 't1', name: 'displayName', propertyId: 2 },
      { twinId: 't1', name: 'tag', propertyId: 3 },
    ],
    values: [
      { propertyId: 1, value: 'from-name' },
      { propertyId: 2, value: 'from-displayName' },
      { propertyId: 3, value: 'from-tag' },
    ],
  });
  assert.equal(resolveTwinDisplayName(d, 't1'), 'from-tag');
});

test('resolve: empty value falls through to the next candidate', () => {
  const d = db({
    props: [
      { twinId: 't1', name: 'displayName', propertyId: 1 },
      { twinId: 't1', name: 'name', propertyId: 2 },
    ],
    values: [
      { propertyId: 1, value: '' },
      { propertyId: 2, value: 'Primary Mill & Grinding' },
    ],
  });
  assert.equal(resolveTwinDisplayName(d, 't1'), 'Primary Mill & Grinding');
});

test('resolve: falls back to the twin id', () => {
  assert.equal(resolveTwinDisplayName(db({}), 't1'), 't1');
  assert.equal(resolveTwinDisplayName(db({ omitTables: true }), 't1'), 't1');
  const noValue = db({ props: [{ twinId: 't1', name: 'displayName', propertyId: 1 }] });
  assert.equal(resolveTwinDisplayName(noValue, 't1'), 't1');
});

test('map: one entry per named twin, priority respected, unnamed absent', () => {
  const d = db({
    props: [
      { twinId: 't1', name: 'name', propertyId: 1 },
      { twinId: 't1', name: 'displayName', propertyId: 2 },
      { twinId: 't2', name: 'name', propertyId: 3 },
      { twinId: 't3', name: 'other', propertyId: 4 },
    ],
    values: [
      { propertyId: 1, value: 'T1 by name' },
      { propertyId: 2, value: 'T1 by displayName' },
      { propertyId: 3, value: 'T2 by name' },
      { propertyId: 4, value: 'ignored' },
    ],
  });
  const map = buildTwinDisplayNameMap(d);
  assert.equal(map.get('t1'), 'T1 by displayName');
  assert.equal(map.get('t2'), 'T2 by name');
  assert.equal(map.has('t3'), false);
  assert.equal(map.size, 2);
});

test('map: value-row order does not matter for priority', () => {
  const d = db({
    props: [
      { twinId: 't1', name: 'displayName', propertyId: 1 },
      { twinId: 't1', name: 'name', propertyId: 2 },
    ],
    // Lower-priority value arrives first in iteration order.
    values: [
      { propertyId: 2, value: 'by name' },
      { propertyId: 1, value: 'by displayName' },
    ],
  });
  assert.equal(buildTwinDisplayNameMap(d).get('t1'), 'by displayName');
});
