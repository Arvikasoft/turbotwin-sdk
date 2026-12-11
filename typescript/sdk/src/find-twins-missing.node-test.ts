/**
 * `findTwinsMissing`: which twins count as missing a
 * location or a binding, and the limit/truncation contract.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { findTwinsMissing, type TwinsMissingCoreConnectionLike } from './tool-handlers/twin';

const tag = (t: string) => ({ tag: t });

function conn(over: Partial<TwinsMissingCoreConnectionLike['db']> = {}): TwinsMissingCoreConnectionLike {
  const twins = [
    { twinId: 'static-unplaced', dtmi: 'dtmi:x:Pump;1' },
    { twinId: 'static-placed', dtmi: 'dtmi:x:Pump;1' },
    { twinId: 'dynamic', dtmi: 'dtmi:x:Truck;1' },
    { twinId: 'abstract', dtmi: 'dtmi:x:Site;1' },
    { twinId: 'section', dtmi: 'dtmi:x:Pump;1' },
    { twinId: 'own-binding', dtmi: 'dtmi:x:Tank;1' },
    { twinId: 'model-bound', dtmi: 'dtmi:x:Bound;1' },
    { twinId: 'no-meta', dtmi: 'dtmi:x:Vehicle;1' },
  ];
  return {
    db: {
      digital_twin: { iter: () => twins },
      turbotwin_metadata: {
        iter: () => [
          { twinId: 'static-unplaced', locationMode: tag('Static') },
          { twinId: 'static-placed', locationMode: tag('Static') },
          { twinId: 'dynamic', locationMode: tag('Dynamic') },
          { twinId: 'abstract', locationMode: tag('None') },
          { twinId: 'section', locationMode: tag('Static'), meshSection: 'Impeller' },
          { twinId: 'own-binding', locationMode: tag('Static') },
          { twinId: 'model-bound', locationMode: tag('Static') },
        ],
      },
      twin_position: { iter: () => [{ twinId: 'static-placed' }, { twinId: 'own-binding' }, { twinId: 'model-bound' }] },
      twin_asset_binding: { iter: () => [{ twinId: 'own-binding' }] },
      model_asset_binding: { iter: () => [{ dtmi: 'dtmi:x:Bound;1' }] },
      twin_property: { iter: () => [{ twinId: 'static-unplaced', name: 'displayName', propertyId: 1 }] },
      primitive_property_string: { iter: () => [{ propertyId: 1, value: 'Pump 3' }] },
      ...over,
    },
  };
}

test('location: every non-Dynamic twin without a twin_position row, mesh sections excluded', async () => {
  const out = JSON.parse(await findTwinsMissing(conn(), { kind: 'location' }));
  // None is add_twin's never-placed default; no metadata row = DTDL import without a location block.
  assert.deepEqual(out.twinIds, ['static-unplaced', 'abstract', 'no-meta']);
  assert.deepEqual(out.twins[0], { twinId: 'static-unplaced', displayName: 'Pump 3', dtmi: 'dtmi:x:Pump;1', mode: 'Static' });
  assert.equal(out.twins[1].mode, 'None');
  assert.equal(out.twins[2].mode, 'unknown');
  assert.equal(out.totalCount, 3);
  assert.equal(out.truncated, false);
});

test('binding: Static and Dynamic twins with neither an own nor a model binding', async () => {
  const out = JSON.parse(await findTwinsMissing(conn(), { kind: 'binding' }));
  assert.deepEqual(out.twinIds, ['static-unplaced', 'static-placed', 'dynamic']);
});

test('limit truncates and reports the full count; out-of-range limits clamp', async () => {
  const c = conn({ twin_position: { iter: () => [] } });
  const out = JSON.parse(await findTwinsMissing(c, { kind: 'location', limit: 1 }));
  assert.equal(out.returned, 1);
  assert.equal(out.totalCount, 6);
  assert.equal(out.truncated, true);
  for (const limit of [0, -5]) {
    assert.equal(JSON.parse(await findTwinsMissing(c, { kind: 'location', limit })).returned, 1);
  }
});

test('empty metadata cache refuses instead of flagging everything', async () => {
  const out = await findTwinsMissing(conn({ turbotwin_metadata: { iter: () => [] } }), { kind: 'location' });
  assert.match(out, /Nothing was checked/);
});
