// An in-app guide rings a `data-tt-spotlight` element. The rail starts folded,
// and a folded Collapse hides the Layers button (visibility: hidden), so the id
// must sit on the burger while folded and on the button once open. The suite has
// no DOM to mount the rail, so this asserts the wiring on the source, as
// onReady.test.mjs does. Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const read = (rel) => readFileSync(fileURLToPath(new URL(rel, import.meta.url)), 'utf8');

test('the burger carries the rail spotlight id only while folded', () => {
  assert.match(read('./ToolRail.tsx'), /spotlightId=\{open \? undefined : spotlightId\}/);
});

test('viewer-layers: the burger while folded, the Layers button while open', () => {
  const page = read('./ViewerPage.tsx');
  // No Layers tool (a host hid it): nothing to guide to, so the burger has no id.
  assert.match(page, /spotlightId=\{hidden\.has\('layers'\) \? undefined : 'viewer-layers'\}/);
  assert.match(page, /spotlightId=\{railOpen \? 'viewer-layers' : undefined\}/);
  assert.doesNotMatch(page, /spotlightId="viewer-layers"/);
});
