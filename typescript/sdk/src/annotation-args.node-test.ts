/**
 * `createAnnotationArgs`: the SATS-JSON positional array HTTP `/call` sends to
 * mp `create_annotation`. Positional means a reordered or inserted reducer
 * param silently shifts every value, so the order is pinned to the generated
 * binding (regenerate bindings after an mp signature change and this fails).
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createAnnotationArgs, handleCreateAnnotation } from './tool-handlers/multiplayer';
import createAnnotationReducer from './generated/multiplayer/create_annotation_reducer';

// Variants are camelCase on the wire: the server refused PascalCase with 400
// "unknown variant `Twin`, expected `twin`".
test('exact positional array, comment by default, twin anchor, session none', () => {
  assert.deepEqual(createAnnotationArgs(42n, { twinId: 'pump-01', content: 'seal weeping' }), [
    42,
    { none: [] },
    { twin: [] },
    { some: 'pump-01' },
    { none: [] },
    { none: [] },
    { none: [] },
    'seal weeping',
    { comment: [] },
    { public: [] },
    { none: [] },
  ]);
  assert.deepEqual(createAnnotationArgs(1n, { twinId: 't', content: 'c', annotationType: 'Issue' })[8], { issue: [] });
});

test('slot order matches the generated create_annotation reducer', () => {
  assert.deepEqual(Object.keys(createAnnotationReducer), [
    'presenceId',
    'sessionId',
    'anchorType',
    'anchorElementId',
    'worldX',
    'worldY',
    'worldZ',
    'content',
    'annotationType',
    'visibility',
    'visibleToIdentitiesJson',
  ]);
  assert.equal(createAnnotationArgs(1n, { twinId: 't', content: 'c' }).length, Object.keys(createAnnotationReducer).length);
});

test('session slot: some(id) when given, never the lobby default', () => {
  assert.deepEqual(createAnnotationArgs(1n, { twinId: 't', content: 'c' }, 5n)[1], { some: 5 });
  assert.throws(() => createAnnotationArgs(1n, { twinId: 't', content: 'c' }, 2n ** 60n), /session id .* safe integer/);
});

test('unsafe presence id throws instead of losing precision', () => {
  assert.throws(() => createAnnotationArgs(2n ** 60n, { twinId: 't', content: 'c' }), /safe integer/);
});

test('handleCreateAnnotation: success names the owner and the panel-only limit; errors are reported', async () => {
  const calls: Array<[string, unknown[]]> = [];
  const ok = await handleCreateAnnotation(async (r, a) => void calls.push([r, a]), 7n, { twinId: 'p', content: 'x' });
  assert.equal(calls[0][0], 'create_annotation');
  assert.equal(calls[0][1][0], 7);
  assert.match(ok, /as you/);
  assert.match(ok, /not as a 3D marker/);
  const bad = await handleCreateAnnotation(
    async () => {
      throw new Error('HTTP 530 nope');
    },
    7n,
    { twinId: 'p', content: 'x' },
  );
  assert.equal(bad, 'Failed to create annotation: HTTP 530 nope');
});
