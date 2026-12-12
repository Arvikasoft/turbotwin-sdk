/**
 * serializeForTool clips a long string for tool results (a collected-rows
 * property is one JSON string of a whole hole's intervals), notes its full
 * length, and passes a clipped string a second time unchanged.
 * serializeForJson, the app-facing serializer, keeps every value whole.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { Identity } from 'spacetimedb';
import { serializeForJson, serializeForTool } from './types';

const rows = JSON.stringify(Array.from({ length: 500 }, (_, i) => ({ from_m: i, to_m: i + 1, au_gpt: (i * 37) % 97 })));

test('a string over 4 KB is clipped with its full length, a short one is kept', () => {
  const out = serializeForTool({ name: 'assays', value: rows, short: 'DH-001', at: 7n }) as Record<string, string>;
  assert.ok(rows.length > 4096);
  assert.equal(
    out.value,
    `${rows.slice(0, 4096)}… (clipped: ${rows.length} chars in all; a collected property: query_collected_rows reads its rows)`,
  );
  assert.equal(out.short, 'DH-001');
  assert.equal(out.at, '7');
});

test('serializing a clipped value again keeps the original length note', () => {
  const once = serializeForTool([rows]);
  assert.deepEqual(serializeForTool({ properties: once }), { properties: once });
});

test('serializeForJson keeps a long string whole', () => {
  assert.deepEqual(serializeForJson({ value: rows }), { value: rows });
});

test('a long string that is not a row array is clipped without the collected-rows pointer', () => {
  const text = 'x'.repeat(5000);
  assert.equal(serializeForTool(text), `${'x'.repeat(4096)}… (clipped: 5000 chars in all)`);
  assert.equal(serializeForTool(serializeForTool(text)), serializeForTool(text));
});

test('an Identity serializes to a string, so a row with an actor survives JSON.stringify', () => {
  // A SpacetimeDB 2.x Identity keeps __identity__ as a bigint; returning it raw threw
  // "Do not know how to serialize a BigInt" in search_tables on an edit_journal hit.
  const out = serializeForTool({ actor: new Identity(0x1234n) }) as Record<string, unknown>;
  assert.equal(out.actor, 0x1234n.toString());
  assert.doesNotThrow(() => JSON.stringify(out));
});
