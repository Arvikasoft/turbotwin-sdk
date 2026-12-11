import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { ICON_VOCABULARY, Icons, MATERIAL_PATHS, iconSvg } from './icons/index.js';

test('every Material icon in the vocabulary has non-empty path data', () => {
  for (const [group, concepts] of Object.entries(ICON_VOCABULARY)) {
    for (const [name, entry] of Object.entries(concepts)) {
      if (typeof entry === 'string') assert.ok(MATERIAL_PATHS[entry], `${group}.${name}: no path for ${entry}`);
      else assert.ok(entry.path.trim(), `${group}.${name}: empty custom path`);
    }
  }
  for (const [name, d] of Object.entries(MATERIAL_PATHS)) assert.ok(d.trim(), `${name}: empty path`);
});

test('concept keys are unique within a group', () => {
  // Object literals silently keep the last duplicate key, so read the source.
  const src = fs.readFileSync(new URL('./icons/vocabulary.ts', import.meta.url), 'utf8');
  for (const group of Object.keys(ICON_VOCABULARY)) {
    const body = src.split(new RegExp(`\\n  ${group}: \\{`))[1].split('\n  },')[0];
    const keys = [...body.matchAll(/^ {4}(\w+):/gm)].map((m) => m[1]);
    assert.deepEqual(keys, [...new Set(keys)], `duplicate key in ${group}`);
    assert.equal(keys.length, Object.keys(ICON_VOCABULARY[group as keyof typeof ICON_VOCABULARY]).length);
  }
});

test('iconSvg renders the path in a 24x24 viewBox', () => {
  const svg = iconSvg(Icons.content.twin, { size: 32, fill: '#fff' });
  assert.ok(svg.includes('viewBox="0 0 24 24"'));
  assert.ok(svg.includes(`d="${Icons.content.twin.path}"`));
  assert.ok(svg.includes('fill="#fff"') && svg.includes('width="32"'));
  assert.ok(iconSvg(Icons.status.public).includes('fill="currentColor"'));
  assert.equal(Icons.content.twin.material, 'Hub');
});

test('the custom free look (drone) glyph has a path', () => {
  assert.equal(Icons.view.cameraFreeLook.material, null);
  assert.ok(Icons.view.cameraFreeLook.path.startsWith('M'));
});
