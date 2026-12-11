/**
 * The file name rule: the same vectors as the asset module's own test, so the
 * TS copy and the module agree.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { isPlainFileName } from './file-names';

test('a plain file name passes', () => {
  for (const good of ['x.glb', 'x..y.glb', 'my model.glb', '.hidden', 'conın$', 'COM10.pak', 'console.log']) {
    assert.equal(isPlainFileName(good), true, JSON.stringify(good));
  }
});

test('a name that can leave its folder, or that Windows rewrites, is refused', () => {
  const bad = ['', '.', '..', 'a/b.glb', 'a\\b.glb', 'a:b.glb', 'x\n.glb', 'x\u0085.glb', 'x.glb.', 'x.glb '];
  const devices = ['NUL', 'nul.glb', 'com1.pak', 'COM0', 'LPT¹', 'aux .txt', 'CONIN$', 'conout$.log'];
  for (const name of [...bad, ...devices]) {
    assert.equal(isPlainFileName(name), false, JSON.stringify(name));
  }
});
