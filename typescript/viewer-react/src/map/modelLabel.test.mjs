// The model label rule (modelLabel.ts). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { modelDisplayName } from './modelLabel.ts';

test("modelDisplayName: the display name, else the DTMI's last segment without the version, also for a bare dtmi", () => {
  assert.equal(modelDisplayName({ dtmi: 'dtmi:com:example:Room;2' }), 'Room');
  assert.equal(modelDisplayName({ dtmi: 'dtmi:com:example:Room' }), 'Room');
  const named = {
    dtmi: 'dtmi:com:example:Pump;1',
    displayName: { entries: [{ value: 'Pump station' }] },
  };
  assert.equal(modelDisplayName(named), 'Pump station');
});

test('modelDisplayName: an empty display name falls back to the DTMI, and a DTMI with no segment to itself', () => {
  assert.equal(
    modelDisplayName({ dtmi: 'dtmi:com:example:Valve;3', displayName: { entries: [] } }),
    'Valve',
  );
  assert.equal(
    modelDisplayName({
      dtmi: 'dtmi:com:example:Valve;3',
      displayName: { entries: [{ value: '' }] },
    }),
    'Valve',
  );
  assert.equal(modelDisplayName({ dtmi: '' }), '');
});
