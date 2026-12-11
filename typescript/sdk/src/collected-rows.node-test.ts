/**
 * `queryCollectedRows`: reads a collected property whole (past the 4 KB tool
 * clip), picks the interval at a depth, filters, projects and limits.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { queryCollectedRows } from './tool-handlers/collected-rows';
import type { TwinCoreConnectionLike } from './tool-handlers/twin';

/** 600 one-metre intervals: well past the 4096-char clip. */
const assays = Array.from({ length: 600 }, (_, i) => ({
  from_m: i,
  to_m: i + 1,
  au_gpt: ((i * 37) % 97) / 10,
  lith: i < 300 ? 'Granite' : 'Schist',
}));

function core(values: Record<string, string>): TwinCoreConnectionLike {
  const props = Object.keys(values).map((name, i) => ({ twinId: 'dh-1', name, propertyId: BigInt(i + 1) }));
  const strings = Object.values(values).map((value, i) => ({ propertyId: BigInt(i + 1), value }));
  return {
    db: {
      digital_twin: {
        iter: () => [{ twinId: 'dh-1', dtmi: 'dtmi:x:Hole;1' }],
        twinId: { find: (id: string) => (id === 'dh-1' ? { twinId: id, dtmi: 'dtmi:x:Hole;1' } : undefined) },
      },
      twin_property: { iter: () => props },
      primitive_property_string: {
        iter: () => strings,
        propertyId: { find: (id: bigint) => strings.find((s) => s.propertyId === id) },
      },
      dtdl_interface: { dtmi: { find: () => undefined } },
    },
    reducers: { updateTwinPropertiesFromJson: async () => {} },
  } as unknown as TwinCoreConnectionLike;
}

const conn = core({
  assays: JSON.stringify(assays),
  survey: JSON.stringify([
    { depth: 0, dip: -60 },
    { depth: 50, dip: -58 },
  ]),
  name: 'DH-1',
});
const q = async (args: Record<string, unknown>) =>
  JSON.parse(await queryCollectedRows(conn, { twinId: 'dh-1', property: 'assays', ...args }));

test('depthAt returns the one interval with from <= d < to, read from the whole value', async () => {
  assert.ok(JSON.stringify(assays).length > 4096);
  const out = await q({ depthAt: 550 });
  assert.deepEqual(out.rows, [assays[550]]);
  assert.equal(out.matched, 1);
  assert.equal(out.totalRows, 600);
  assert.deepEqual(out.interval, { from: 'from_m', to: 'to_m' });
  // A boundary belongs to the interval that starts there.
  assert.deepEqual(
    (await q({ depthAt: 50 })).rows.map((r: { from_m: number }) => r.from_m),
    [50],
  );
});

test('where, fields and limit: count all matches, return at most limit', async () => {
  const out = await q({
    where: [
      { field: 'AU_GPT', op: 'gte', value: 9 },
      { field: 'lith', op: 'eq', value: 'schist' },
    ],
    fields: ['from_m', 'au_gpt'],
    limit: 3,
  });
  const expected = assays.filter((a) => a.au_gpt >= 9 && a.lith === 'Schist');
  assert.equal(out.matched, expected.length);
  assert.equal(out.truncated, true);
  assert.deepEqual(
    out.rows,
    expected.slice(0, 3).map((a) => ({ from_m: a.from_m, au_gpt: a.au_gpt })),
  );
  assert.equal((await q({ limit: 1000 })).rows.length, 200);
  assert.equal((await q({})).rows.length, 50);
});

test('a missing interval pair, an unknown field or a non-collected property is said plainly', async () => {
  const noInterval = JSON.parse(await queryCollectedRows(conn, { twinId: 'dh-1', property: 'survey', depthAt: 10 }));
  assert.match(noInterval.error, /no from\/to interval fields/);
  assert.deepEqual(noInterval.fields, ['depth', 'dip']);
  assert.match((await q({ where: [{ field: 'cu_pct', op: 'gt', value: 1 }] })).error, /No field "cu_pct"/);
  assert.match(await queryCollectedRows(conn, { twinId: 'dh-1', property: 'name' }), /not a collected property/);
  assert.match(
    await queryCollectedRows(conn, { twinId: 'dh-1', property: 'grade' }),
    /no property "grade".*assays, survey, name/,
  );
  assert.match(await queryCollectedRows(conn, { twinId: 'dh-9', property: 'assays' }), /not found/);
});

test('fromDepth/toDepth and depth_from/depth_to name an interval too', async () => {
  for (const [from, to] of [
    ['fromDepth', 'toDepth'],
    ['depth_from', 'depth_to'],
  ]) {
    const c = core({
      log: JSON.stringify([
        { [from]: 0, [to]: 10, v: 'a' },
        { [from]: 10, [to]: 20, v: 'b' },
      ]),
    });
    const out = JSON.parse(await queryCollectedRows(c, { twinId: 'dh-1', property: 'log', depthAt: 12.5 }));
    assert.deepEqual(
      out.rows.map((r: { v: string }) => r.v),
      ['b'],
    );
  }
});
