/**
 * `searchTwins` tool handler (TWIN-DISPLAY-NAME follow-up): pins that the
 * query matches display name, twin id, AND model DTMI case-insensitively,
 * and that an empty query lists the first twins.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { listTwins, searchTwins, type TwinCoreConnectionLike } from './tool-handlers/twin';

function conn(): TwinCoreConnectionLike {
  const twins = [
    { twinId: 'OPS_TRK_777_08', dtmi: 'dtmi:example:HaulTruck;1' },
    { twinId: 'mill-1', dtmi: 'dtmi:example:BallMill;1' },
    { twinId: 'pump-3', dtmi: 'dtmi:example:Pump;1' },
  ];
  return {
    db: {
      digital_twin: {
        iter: () => twins,
        twinId: { find: (id: string) => twins.find((t) => t.twinId === id) },
      },
      twin_property: {
        iter: () => [{ twinId: 'mill-1', name: 'displayName', propertyId: 1 }],
      },
      primitive_property_string: {
        iter: () => [{ propertyId: 1, value: 'Primary Mill & Grinding' }],
      },
      dtdl_interface: { dtmi: { find: () => undefined } },
    },
    reducers: {
      updateTwinPropertiesFromJson: async () => {},
    },
  };
}

test('search: matches display name case-insensitively', async () => {
  const out = JSON.parse(await searchTwins(conn(), { query: 'grinding' }));
  assert.equal(out.returned, 1);
  assert.deepEqual(out.twins[0], {
    twinId: 'mill-1',
    displayName: 'Primary Mill & Grinding',
    dtmi: 'dtmi:example:BallMill;1',
  });
});

test('search: matches twin id and DTMI', async () => {
  const byId = JSON.parse(await searchTwins(conn(), { query: 'trk_777' }));
  assert.equal(byId.twins[0].twinId, 'OPS_TRK_777_08');
  const byDtmi = JSON.parse(await searchTwins(conn(), { query: 'pump;1' }));
  assert.equal(byDtmi.twins[0].twinId, 'pump-3');
});

test('search: empty query lists twins, limit caps', async () => {
  const out = JSON.parse(await searchTwins(conn(), { query: '', limit: 2 }));
  assert.equal(out.totalCount, 3);
  assert.equal(out.returned, 2);
});

test('list: a dtmi no twin has is a wrong dtmi, not zero twins: the note names the models there are', async () => {
  for (const dtmi of ['HaulTruck', 'dtmi:example:HaulTruck', 'dtmi:example:haultruck;1']) {
    const out = JSON.parse(await listTwins(conn(), { dtmi, limit: 1 }));
    assert.equal(out.totalCount, 0);
    assert.match(out.note, new RegExp(`No twin has the exact model "${dtmi}"`));
    assert.match(out.note, /dtmi:example:HaulTruck;1 \(1\)/);
    assert.match(out.note, /dtmi:example:Pump;1 \(1\)/);
  }
});

test('list: the exact dtmi counts and carries no note, and no filter carries no note', async () => {
  const exact = JSON.parse(await listTwins(conn(), { dtmi: 'dtmi:example:Pump;1', limit: 1 }));
  assert.equal(exact.totalCount, 1);
  assert.equal(exact.note, undefined);
  assert.equal(JSON.parse(await listTwins(conn(), {})).note, undefined);
});
