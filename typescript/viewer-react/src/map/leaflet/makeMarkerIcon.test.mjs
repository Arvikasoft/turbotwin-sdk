// @vitest-environment jsdom
// The icon of one twin marker (makeMarkerIcon.ts): the selected look, the pick rings, the name pill
// and the data attributes scripts read. The heading nose has its own tests in headingNose.test.mjs.
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { makeMarkerIcon } from './makeMarkerIcon.ts';
import { markerSelectionRing } from '../markerIcons.ts';
import { SELECTION_MARK } from '../selectionMark.ts';

const COLORS = { fill: '#336699', stroke: '#224466' };
const PUMP = { twinId: 'pump-1', locationMode: 'Static' };
const htmlOf = (icon) => icon.options.html;
const rootOf = (icon) => {
  const host = document.createElement('div');
  host.innerHTML = htmlOf(icon);
  return host.firstElementChild;
};

test('a selected marker keeps its colours and is ringed in its fill; the twin and its selection are on one element', () => {
  const icon = makeMarkerIcon(PUMP, COLORS, { selected: true });
  const root = rootOf(icon);
  assert.equal(root.getAttribute('data-tt-twin'), 'pump-1');
  assert.equal(root.getAttribute('data-tt-selected'), 'true');
  const ring = root.querySelector('svg');
  assert.ok(ring, 'the ring');
  assert.equal(ring.querySelectorAll(`[stroke="${COLORS.fill}"]`).length, 1);
  assert.equal(
    ring.querySelector(`[stroke="${SELECTION_MARK.haloColor}"]`),
    null,
    'no halo by default',
  );
  assert.ok(!htmlOf(icon).includes('#FF5722'), 'not the orange-red selection colour');
  assert.ok(!htmlOf(icon).includes('tt-map-pulse'), 'a steady ring: no pulse');
  assert.deepEqual(icon.options.iconSize, [22, 22], 'the selected size, as before');

  const plain = rootOf(makeMarkerIcon(PUMP, COLORS));
  assert.equal(plain.getAttribute('data-tt-selected'), null);
  assert.equal(plain.querySelector('svg'), null, 'no ring');
});

test('over dark imagery the ring gets the light halo; an unselected marker has none', () => {
  const ring = rootOf(makeMarkerIcon(PUMP, COLORS, { selected: true, halo: true })).querySelector(
    'svg',
  );
  const halo = ring.querySelector(`[stroke="${SELECTION_MARK.haloColor}"]`);
  assert.ok(halo, 'the halo');
  assert.equal(Number(halo.getAttribute('stroke-opacity')), SELECTION_MARK.haloOpacity);
  assert.equal(rootOf(makeMarkerIcon(PUMP, COLORS, { halo: true })).querySelector('svg'), null);
});

test('a valid pick target still pulses green; a selected marker shows its ring instead', () => {
  const pick = htmlOf(makeMarkerIcon(PUMP, COLORS, { pick: 'valid' }));
  assert.ok(pick.includes('tt-map-pulse') && pick.includes('#4caf50'));
  const both = htmlOf(makeMarkerIcon(PUMP, COLORS, { selected: true, pick: 'valid' }));
  assert.ok(!both.includes('tt-map-pulse') && !both.includes('#4caf50'));
});

// The nose's wrapper reaches `outset` px past the marker's box, with the 5 px nose at its edge.
const noseOutsetOf = (html) =>
  -Number(html.match(/data-tt-heading style="[^"]*inset:(-?[\d.]+)px/)[1]);
// The pill hangs `gap` px under the marker's box.
const pillGapOf = (html) => Number(html.match(/top:calc\(100% \+ ([\d.]+)px\)/)[1]);

test("the nose, the name pill and the tooltip stay outside a selected marker's ring and halo", () => {
  for (const locationMode of ['Static', 'Dynamic', 'None']) {
    for (const thumbnailUrl of [undefined, 'https://x.test/t.png']) {
      const entry = { twinId: 't', locationMode, thumbnailUrl };
      const what = `${locationMode}${thumbnailUrl ? ' with a thumbnail' : ''}`;
      // The halo or not: nothing moves with the base layer.
      for (const halo of [false, true]) {
        const icon = makeMarkerIcon(entry, COLORS, {
          selected: true,
          noseRotation: 30,
          label: 'Truck 7',
          halo,
        });
        const size = icon.options.iconSize[0];
        const { reach } = markerSelectionRing({
          mode: locationMode,
          size,
          color: COLORS.fill,
          thumbnail: !!thumbnailUrl,
          halo: true,
        });
        const html = htmlOf(icon);
        assert.ok(size / 2 + noseOutsetOf(html) - 5 >= reach.max + 1, `${what}: the nose`);
        assert.ok(size / 2 + pillGapOf(html) >= reach.down + 3, `${what}: the pill`);
        // The nose turns in place, so the pill hangs past its tip whatever the heading.
        assert.ok(pillGapOf(html) > noseOutsetOf(html), `${what}: the pill under the nose`);
        assert.ok(-icon.options.tooltipAnchor[1] >= reach.up, `${what}: the tooltip`);
      }
    }
  }
});

test('an unselected marker keeps its nose just outside it, and its pill 3 px under it or past the nose', () => {
  const html = htmlOf(makeMarkerIcon(PUMP, COLORS, { noseRotation: 0, label: 'Pump' }));
  assert.equal(noseOutsetOf(html), 5);
  assert.equal(pillGapOf(html), 6, 'a pixel past the tip of the nose');
  assert.equal(pillGapOf(htmlOf(makeMarkerIcon(PUMP, COLORS, { label: 'Pump' }))), 3, 'no nose');
});
