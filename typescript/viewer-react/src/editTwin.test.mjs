// Unit tests for editTwin.ts (ViewerPage's controlled vs uncontrolled Move & rotate).
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { editTwinIdOf } from './editTwin.ts';

test('uncontrolled: the selected twin while the page is editing, else none', () => {
  assert.equal(editTwinIdOf(undefined, true, 'p1'), 'p1');
  assert.equal(editTwinIdOf(undefined, false, 'p1'), null);
  assert.equal(editTwinIdOf(undefined, true, null), null);
});

test('controlled: the host twin wins over the page flag and the selection', () => {
  assert.equal(editTwinIdOf({ twinId: 'p2' }, false, 'p1'), 'p2');
  assert.equal(
    editTwinIdOf({ twinId: 'p2' }, false, null),
    'p2',
    'an edit started in another view, before select() lands',
  );
  assert.equal(editTwinIdOf({ twinId: null }, true, 'p1'), null, 'the host stopped editing');
});
