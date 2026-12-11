/**
 * query_temporal accepts only the project core/telemetry modules.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createTemporalTools } from '../src/tools/temporal-tools.ts';

test('query_temporal module is limited to core|telemetry', () => {
  const schema = createTemporalTools({})[0].inputSchema;
  assert.equal(schema.safeParse({ module: 'org', sql: 'x' }).success, false);
  assert.equal(schema.safeParse({ module: 'connector', sql: 'x' }).success, false);
  assert.equal(schema.safeParse({ module: 'core', sql: 'x' }).success, true);
  assert.equal(schema.safeParse({ module: 'telemetry', sql: 'x' }).success, true);
});
