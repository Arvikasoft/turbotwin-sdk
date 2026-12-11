// The model and relationship colours (modelColors.ts). Run: `npm test` (vp test).
// Unreal's FModelColor::Generate and Bevy's ModelHues mirror these strings byte for byte:
// a change here is a cross-client break, not a refactor. The other clients check the same
// rules against modelColorVectors.json and relationshipColorVectors.json, which
// `node scripts/generate-color-vectors.mjs` writes from this module.
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import {
  DEFAULT_MODEL_COLORS,
  RELATIONSHIP_LIGHTNESS,
  RELATIONSHIP_SATURATION,
  dtmiHash,
  goldenAngleHues,
  modelColor,
  modelMarkerColors,
  relationshipColor,
  relationshipHue,
  shadedColor,
} from './modelColors.ts';
import * as colors from './modelColors.ts';

const readVectors = (name) => JSON.parse(readFileSync(new URL(name, import.meta.url), 'utf8'));
const modelVectors = readVectors('./modelColorVectors.json');
const relationshipVectors = readVectors('./relationshipColorVectors.json');

const c = (bg, border) => ({ bg, border });

test('modelColor pins the family-hash output when the model has no ranked hue', () => {
  assert.deepEqual(
    modelColor('dtmi:a:Root;1', null, true),
    c('hsl(169, 65%, 55%)', 'hsl(169, 65%, 70%)'),
  );
  assert.deepEqual(
    modelColor('dtmi:a:Root;1', null, false),
    c('hsl(169, 70%, 50%)', 'hsl(169, 70%, 35%)'),
  );
  assert.deepEqual(
    modelColor('dtmi:a:Leaf;1', 'dtmi:a:Root;1', true),
    c('hsl(169, 59%, 55%)', 'hsl(169, 59%, 70%)'),
  );
  assert.deepEqual(
    modelColor('dtmi:a:Leaf;1', 'dtmi:a:Root;1', false),
    c('hsl(169, 64%, 50%)', 'hsl(169, 64%, 35%)'),
  );
  // a model that names itself as parent is a root
  assert.deepEqual(
    modelColor('dtmi:a:Root;1', 'dtmi:a:Root;1', true),
    c('hsl(169, 65%, 55%)', 'hsl(169, 65%, 70%)'),
  );
});

test('modelColor pins the golden-angle output over the ranked models', () => {
  const hues = goldenAngleHues(['dtmi:a:Root;1', 'dtmi:a:Leaf;1', 'dtmi:a:Other;1']);
  assert.deepEqual(
    modelColor('dtmi:a:Root;1', null, true, hues),
    c('hsl(275, 65%, 55%)', 'hsl(275, 65%, 70%)'),
  );
  assert.deepEqual(
    modelColor('dtmi:a:Leaf;1', 'dtmi:a:Root;1', false, hues),
    c('hsl(0, 64%, 50%)', 'hsl(0, 64%, 35%)'),
  );
  assert.deepEqual(
    modelColor('dtmi:a:Other;1', null, false, hues),
    c('hsl(138, 70%, 50%)', 'hsl(138, 70%, 35%)'),
  );
  // a model the ranking lacks falls back to its family hash
  assert.deepEqual(
    modelColor('dtmi:a:Unknown;1', 'dtmi:a:Root;1', true, hues),
    c('hsl(169, 71%, 63%)', 'hsl(169, 71%, 78%)'),
  );
});

test('modelColor gives every shared model test vector (the contract the other clients check)', () => {
  const hues = goldenAngleHues(modelVectors.models);
  for (const v of modelVectors.vectors) {
    const parent = [...v.parents].sort()[0] ?? null;
    for (const [isDark, t] of [
      [true, v.dark],
      [false, v.light],
    ]) {
      assert.deepEqual(
        modelColor(v.dtmi, parent, isDark, hues),
        c(
          `hsl(${v.hue}, ${t.saturation}%, ${t.lightness}%)`,
          `hsl(${v.hue}, ${t.saturation}%, ${t.borderLightness}%)`,
        ),
        v.case,
      );
    }
  }
  // Every rule keeps a vector: a ranked and an unranked model with a parent, a shade from a
  // negative hash, and two parents whose code-unit order differs from their case-insensitive order.
  const ranked = new Set(modelVectors.models);
  const withParent = modelVectors.vectors.filter((v) => v.parents.some((p) => p !== v.dtmi));
  assert.ok(withParent.some((v) => ranked.has(v.dtmi)));
  assert.ok(withParent.some((v) => !ranked.has(v.dtmi)));
  assert.ok(withParent.some((v) => dtmiHash(v.dtmi) < 0));
  assert.ok(
    modelVectors.vectors.some((v) => {
      const [first, second] = [...v.parents].sort();
      return second !== undefined && first.toLowerCase() > second.toLowerCase();
    }),
  );
});

test('goldenAngleHues ranks by sorted key, whatever the order and repeats', () => {
  assert.deepEqual([...goldenAngleHues(['b', 'a', 'b'])], [...goldenAngleHues(['a', 'b'])]);
  assert.deepEqual([...goldenAngleHues(['b', 'a'])].sort(), [
    ['a', 0],
    ['b', 138],
  ]);
});

test('a twin with no model takes the default colours', () => {
  assert.deepEqual(modelColor(null, null, true), DEFAULT_MODEL_COLORS);
  assert.deepEqual(modelColor('', 'dtmi:a:Root;1', false), DEFAULT_MODEL_COLORS);
});

test('modelMarkerColors is the model colours as fill and stroke', () => {
  const { bg, border } = modelColor('dtmi:a:Leaf;1', 'dtmi:a:Root;1', true);
  assert.deepEqual(modelMarkerColors('dtmi:a:Leaf;1', 'dtmi:a:Root;1', true), {
    fill: bg,
    stroke: border,
  });
});

test('relationshipColor: direction wins over the name, and the per-name hue is stable', () => {
  assert.equal(relationshipColor('HasPit', 'outgoing'), '#e07012');
  assert.equal(relationshipColor('HasPit', 'incoming'), '#14b8a6');
  assert.equal(
    relationshipColor('HasPit', 'outgoing', { outgoing: 'red', incoming: 'blue' }),
    'red',
  );
  assert.equal(relationshipColor('HasPit'), relationshipColor('HasPit'));
  assert.notEqual(relationshipColor('HasPit'), relationshipColor('ConnectsTo'));
  assert.match(relationshipColor('HasPit'), /^hsl\(\d+, 30%, 74%\)$/);
});

// CSS Color 4 HSL to sRGB, each channel rounded to 0..255: how the vectors' hex was made.
function hslHex(h, s, l) {
  const a = (s / 100) * Math.min(l / 100, 1 - l / 100);
  const f = (n) => {
    const k = (n + h / 30) % 12;
    return Math.round(255 * (l / 100 - a * Math.max(-1, Math.min(k - 3, 9 - k, 1))));
  };
  return `#${[f(0), f(8), f(4)].map((v) => v.toString(16).padStart(2, '0')).join('')}`;
}

test('relationshipColor gives every shared test vector (the contract the other clients check)', () => {
  assert.equal(relationshipVectors.saturation, RELATIONSHIP_SATURATION);
  assert.equal(relationshipVectors.lightness, RELATIONSHIP_LIGHTNESS);
  assert.ok(relationshipVectors.vectors.length >= 10);
  for (const v of relationshipVectors.vectors) {
    assert.equal(dtmiHash(v.name), v.hash, v.name);
    assert.equal(relationshipHue(v.name), v.hue, v.name);
    assert.equal(relationshipColor(v.name), v.css, v.name);
    assert.equal(
      hslHex(v.hue, relationshipVectors.saturation, relationshipVectors.lightness),
      v.hex,
      v.name,
    );
  }
  // A name outside the Basic Multilingual Plane hashes its UTF-16 code units (two for the emoji).
  assert.ok(relationshipVectors.vectors.some((v) => [...v.name].length < v.name.length));
});

test('a relationship is paler than every model shade, so it never looks like a twin', () => {
  for (let i = 0; i < 2000; i++) {
    const shade = i === 0 ? null : Math.imul(i, 0x9e3779b1);
    const [, s, l] = shadedColor(i % 360, shade, true)
      .bg.match(/hsl\(\d+, (\d+)%, (\d+)%\)/)
      .map(Number);
    assert.ok(RELATIONSHIP_SATURATION < s, `saturation ${s}`);
    assert.ok(RELATIONSHIP_LIGHTNESS > l, `lightness ${l}`);
  }
});

test('the vector files are what scripts/generate-color-vectors.mjs writes from this module', async () => {
  const { generateColorVectors } = await import('../../../../scripts/generate-color-vectors.mjs');
  for (const [file, text] of generateColorVectors(colors)) {
    assert.equal(
      readFileSync(file, 'utf8').replaceAll('\r\n', '\n'),
      text,
      `${file} is stale: run node scripts/generate-color-vectors.mjs`,
    );
  }
});
