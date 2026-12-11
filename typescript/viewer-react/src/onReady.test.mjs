// `onReady` (TwinViewerHost / ViewerPage): the host's signal that the viewer
// takes messages. The imperative handle drops what is sent before `ready`, so
// an agent camera command that arrives while the viewer boots was lost; the
// webclient now buffers it and drains it from this callback.
//
// The suite runs in a node environment with no DOM to mount the component,
// so this asserts the wiring on the source (the same approach as
// webclient's useMultiplayer.test.mjs). Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const read = (rel) => readFileSync(fileURLToPath(new URL(rel, import.meta.url)), 'utf8');
const host = read('./TwinViewerHost.tsx');
const page = read('./ViewerPage.tsx');

test('TwinViewerHost declares onReady and calls it once ready, after the auth send', () => {
  assert.match(host, /onReady\?: \(protocolVersion: number\) => void;/);
  const auth = host.indexOf("sendMessage({ type: 'auth', token, orgId, projectId });");
  const call = host.indexOf('if (ready) cbRef.current.onReady?.(viewerProtocol.current);');
  assert.ok(auth > 0, 'the auth send exists');
  assert.ok(call > auth, 'onReady runs in an effect after the auth effect');
  assert.match(
    host,
    /if \(ready\) cbRef\.current\.onReady\?\.\(viewerProtocol\.current\);\s*\}, \[ready\]\);/,
    'the onReady effect depends on ready alone, so it fires once per mount',
  );
  // Dispatched through cbRef like every other callback, so an inline arrow
  // from the host does not re-register the message listener.
  const cbInit = host.slice(
    host.indexOf('const cbRef = useRef({'),
    host.indexOf('const [ready, setReady]'),
  );
  assert.equal(
    cbInit.match(/\bonReady,/g)?.length,
    2,
    'onReady is in the cbRef initialiser and its refresh',
  );
});

test('ViewerPage forwards onReady to TwinViewerHost', () => {
  assert.match(page, /onReady\?: \(protocolVersion: number\) => void;/);
  assert.match(page, /onReady=\{onReady\}/);
});
