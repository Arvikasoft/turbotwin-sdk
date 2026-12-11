// Characterization tests for the marker helpers in markerIcons.ts: escapeHtml,
// safeMarkerThumbnailUrl, markerInnerHtml, the selection ring and the pick ring's pulse keyframes.
// The golden strings pin the marker HTML the map draws, so a change to any silhouette shows up
// here.
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  MARKER_PULSE,
  ensureMarkerPulseKeyframes,
  escapeHtml,
  safeMarkerThumbnailUrl,
  markerInnerHtml,
  markerSelectionRing,
} from './markerIcons.ts';
import { SELECTION_MARK } from './selectionMark.ts';

test('escapeHtml escapes the five HTML metacharacters', () => {
  assert.equal(escapeHtml('plain-id_1'), 'plain-id_1');
  assert.equal(escapeHtml(`<b>"x"&'y'</b>`), '&lt;b&gt;&quot;x&quot;&amp;&#39;y&#39;&lt;/b&gt;');
  assert.equal(escapeHtml(''), '');
});

test('safeMarkerThumbnailUrl accepts http(s) and data:image URLs only', () => {
  assert.equal(safeMarkerThumbnailUrl(undefined), undefined);
  assert.equal(safeMarkerThumbnailUrl(''), undefined);
  assert.equal(safeMarkerThumbnailUrl('https://x.test/t.png'), 'https://x.test/t.png');
  assert.equal(safeMarkerThumbnailUrl('HTTP://x.test/t.png'), 'HTTP://x.test/t.png');
  assert.equal(safeMarkerThumbnailUrl('data:image/png;base64,AAAA'), 'data:image/png;base64,AAAA');
  assert.equal(safeMarkerThumbnailUrl('javascript:alert(1)'), undefined);
  assert.equal(safeMarkerThumbnailUrl('data:text/html;base64,AAAA'), undefined);
  assert.equal(safeMarkerThumbnailUrl('/relative.png'), undefined);
  // The scheme check is anchored: an allowed scheme later in the string must not pass.
  assert.equal(safeMarkerThumbnailUrl('evil:https://x.test/a'), undefined);
  assert.equal(safeMarkerThumbnailUrl('evil:data:image/png;base64,AAAA'), undefined);
});

test('safeMarkerThumbnailUrl rejects characters that break out of the inline style', () => {
  const bad = [`'`, '"', '(', ')', '<', '>', '\\', ' ', '\t', '\n', '\u0000'];
  for (const c of bad) {
    const url = `https://x.test/a${c}b`;
    assert.equal(safeMarkerThumbnailUrl(url), undefined, JSON.stringify(url));
  }
});

const GOLDEN = {
  'Static|false|plain':
    '<div style="box-sizing:border-box;width:16px;height:16px;border-radius:50%;background:#112233;border:2px solid #445566;box-shadow:0 1px 3px rgba(0,0,0,0.4);opacity:0.9"></div>',
  'Static|false|thumb':
    '<div style="box-sizing:border-box;width:16px;height:16px;border-radius:50%;border:2px solid #445566;background-color:#000;background-image:url(\'https://x.test/t.png\');background-size:cover;background-position:center;background-clip:padding-box;box-shadow:0 1px 3px rgba(0,0,0,0.4);opacity:0.9"></div>',
  'Static|true|plain':
    '<div style="box-sizing:border-box;width:22px;height:22px;border-radius:50%;background:#112233;border:3px solid #445566;box-shadow:0 1px 6px rgba(0,0,0,0.55);opacity:1"></div>',
  'Static|true|thumb':
    '<div style="box-sizing:border-box;width:22px;height:22px;border-radius:50%;border:3px solid #445566;background-color:#000;background-image:url(\'https://x.test/t.png\');background-size:cover;background-position:center;background-clip:padding-box;box-shadow:0 1px 6px rgba(0,0,0,0.55);opacity:1"></div>',
  'Dynamic|false|plain':
    '<div style="position:relative;width:16px;height:16px;background:#445566;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%);filter:drop-shadow(0 1px 2px rgba(0,0,0,0.4));opacity:0.9"><div style="position:absolute;inset:1.5px;background:#112233;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%)"></div></div>',
  'Dynamic|false|thumb':
    '<div style="position:relative;width:16px;height:16px;background:#445566;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%);filter:drop-shadow(0 1px 2px rgba(0,0,0,0.4));opacity:0.9"><div style="position:absolute;inset:1.5px;background-color:#000;background-image:url(\'https://x.test/t.png\');background-size:cover;background-position:center;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%)"></div></div>',
  'Dynamic|true|plain':
    '<div style="position:relative;width:22px;height:22px;background:#445566;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%);filter:drop-shadow(0 1px 3px rgba(0,0,0,0.55));opacity:1"><div style="position:absolute;inset:2.5px;background:#112233;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%)"></div></div>',
  'Dynamic|true|thumb':
    '<div style="position:relative;width:22px;height:22px;background:#445566;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%);filter:drop-shadow(0 1px 3px rgba(0,0,0,0.55));opacity:1"><div style="position:absolute;inset:2.5px;background-color:#000;background-image:url(\'https://x.test/t.png\');background-size:cover;background-position:center;clip-path:polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%)"></div></div>',
  'None|false|plain':
    '<div style="box-sizing:border-box;width:16px;height:16px;background:#112233;border:2px solid #445566;box-shadow:0 1px 3px rgba(0,0,0,0.4);opacity:0.9;transform:rotate(45deg)"></div>',
  'None|false|thumb':
    '<div style="position:relative;width:16px;height:16px;background:#445566;clip-path:polygon(50% 0%, 100% 50%, 50% 100%, 0% 50%);filter:drop-shadow(0 1px 2px rgba(0,0,0,0.4));opacity:0.9"><div style="position:absolute;inset:1.5px;background-color:#000;background-image:url(\'https://x.test/t.png\');background-size:cover;background-position:center;clip-path:polygon(50% 0%, 100% 50%, 50% 100%, 0% 50%)"></div></div>',
  'None|true|plain':
    '<div style="box-sizing:border-box;width:22px;height:22px;background:#112233;border:3px solid #445566;box-shadow:0 1px 6px rgba(0,0,0,0.55);opacity:1;transform:rotate(45deg)"></div>',
  'None|true|thumb':
    '<div style="position:relative;width:22px;height:22px;background:#445566;clip-path:polygon(50% 0%, 100% 50%, 50% 100%, 0% 50%);filter:drop-shadow(0 1px 3px rgba(0,0,0,0.55));opacity:1"><div style="position:absolute;inset:2.5px;background-color:#000;background-image:url(\'https://x.test/t.png\');background-size:cover;background-position:center;clip-path:polygon(50% 0%, 100% 50%, 50% 100%, 0% 50%)"></div></div>',
};

test('markerInnerHtml output is pinned for every mode x selection x thumbnail', () => {
  for (const mode of ['Static', 'Dynamic', 'None']) {
    for (const sel of [false, true]) {
      for (const th of [undefined, 'https://x.test/t.png']) {
        const key = `${mode}|${sel}|${th ? 'thumb' : 'plain'}`;
        const html = markerInnerHtml({
          mode,
          size: sel ? 22 : 16,
          fill: '#112233',
          stroke: '#445566',
          isSelected: sel,
          thumbnailUrl: th,
        });
        assert.equal(html, GOLDEN[key], key);
      }
    }
  }
});

test('a selected marker keeps its own fill and outline: no selection colour, no glow', () => {
  for (const mode of ['Static', 'Dynamic', 'None']) {
    for (const thumbnailUrl of [undefined, 'https://x.test/t.png']) {
      const html = markerInnerHtml({
        mode,
        size: 22,
        fill: '#112233',
        stroke: '#445566',
        isSelected: true,
        thumbnailUrl,
      });
      assert.ok(html.includes('#445566') && !html.includes('#FF5722'), `${mode} ${!!thumbnailUrl}`);
    }
  }
});

const { gapPx, ringPx, haloPx, haloOpacity, haloColor } = SELECTION_MARK;
const ringOf = (mode, size, thumbnail, halo = false) =>
  markerSelectionRing({ mode, size, color: '#112233', thumbnail, halo });

test('the ring of a round marker: in the marker fill, a gap outside it; the halo only when asked', () => {
  const { html, reach } = ringOf('Static', 22, false);
  assert.ok(
    html.includes(
      `<circle r="${11 + gapPx + ringPx / 2}" fill="none" stroke="#112233" stroke-width="${ringPx}"/>`,
    ),
    html,
  );
  assert.ok(!html.includes(haloColor), 'no halo');
  assert.ok(html.includes('pointer-events:none') && html.includes('overflow:visible'));
  const out = 11 + gapPx + ringPx + haloPx;
  assert.deepEqual(reach, { max: out, up: out, down: out }, 'the reach counts the halo');

  const lit = ringOf('Static', 22, false, true);
  assert.ok(
    lit.html.includes(
      `<circle r="${11 + gapPx + ringPx + haloPx / 2}" fill="none" stroke="${haloColor}" stroke-width="${haloPx}" stroke-opacity="${haloOpacity}"/>`,
    ),
    lit.html,
  );
  assert.deepEqual(lit.reach, reach, 'the halo moves nothing else');
});

// The silhouettes markerInnerHtml draws, centred on (0, 0): the hexagon fills its box, the plain
// diamond is the box turned 45 degrees, the thumbnail diamond is clipped inside the box.
const CORNERS = {
  Dynamic: (h) => [
    [-h / 2, -h],
    [h / 2, -h],
    [h, 0],
    [h / 2, h],
    [-h / 2, h],
    [-h, 0],
  ],
  None: (h) => [
    [0, -h * Math.SQRT2],
    [h * Math.SQRT2, 0],
    [0, h * Math.SQRT2],
    [-h * Math.SQRT2, 0],
  ],
  NoneThumb: (h) => [
    [0, -h],
    [h, 0],
    [0, h],
    [-h, 0],
  ],
};
const pointsOf = (html, nth = 0) =>
  [...html.matchAll(/points="([^"]+)"/g)][nth][1].split(' ').map((p) => p.split(',').map(Number));

test('the ring of a hexagon or a diamond follows its edges, the same gap outside each', () => {
  for (const [name, size, thumbnail] of [
    ['Dynamic', 22, false],
    ['Dynamic', 40, true],
    ['None', 22, false],
    ['NoneThumb', 40, true],
  ]) {
    const mode = name === 'NoneThumb' ? 'None' : name;
    const corners = CORNERS[name](size / 2);
    const ring = pointsOf(ringOf(mode, size, thumbnail).html);
    assert.equal(ring.length, corners.length, name);
    // Each ring edge runs parallel to a marker edge, gap + half the ring width outside it: every
    // marker corner lies inside each ring edge, and the two corners of its own edge at that distance.
    ring.forEach((p, i) => {
      const q = ring[(i + 1) % ring.length];
      const len = Math.hypot(q[0] - p[0], q[1] - p[1]);
      const dist = (c) => ((q[0] - p[0]) * (c[1] - p[1]) - (q[1] - p[1]) * (c[0] - p[0])) / len;
      const sign = Math.sign(dist([0, 0]));
      const inside = corners.map((c) => dist(c) * sign);
      assert.ok(
        Math.abs(Math.min(...inside) - (gapPx + ringPx / 2)) < 0.02,
        `${name} edge ${i}: ${inside}`,
      );
    });
    // The halo is the same outline, half a halo past the ring.
    const halo = pointsOf(ringOf(mode, size, thumbnail, true).html, 0);
    assert.equal(halo.length, corners.length);
  }
});

test('a ring reaches past the corners of a hexagon and of a diamond, and straight up and down past its edges', () => {
  const hex = ringOf('Dynamic', 22, false).reach;
  const out = gapPx + ringPx + haloPx;
  assert.equal(hex.up, 11 + out);
  assert.equal(hex.down, 11 + out);
  assert.ok(hex.max > Math.hypot(5.5, 11) + out, `the corners reach further: ${hex.max}`);
  const diamond = ringOf('None', 22, false).reach;
  assert.ok(Math.abs(diamond.max - (11 * Math.SQRT2 + out * Math.SQRT2)) < 1e-9, `${diamond.max}`);
  assert.equal(diamond.up, diamond.max);
});

// A document with just what ensureMarkerPulseKeyframes touches: the head and lookup by id.
function fakeDocument(existingIds = []) {
  const head = [];
  return {
    head: { appendChild: (el) => head.push(el) },
    getElementById: (id) =>
      existingIds.includes(id) ? {} : (head.find((el) => el.id === id) ?? null),
    createElement: (tagName) => ({ tagName, id: '', textContent: '' }),
    added: head,
  };
}

test('ensureMarkerPulseKeyframes adds the pulse keyframes to the page once', () => {
  const doc = fakeDocument();
  ensureMarkerPulseKeyframes(doc);
  ensureMarkerPulseKeyframes(doc);
  assert.equal(doc.added.length, 1);
  const [style] = doc.added;
  assert.equal(style.tagName, 'style');
  assert.equal(style.id, 'tt-map-pulse-style');
  assert.equal(
    style.textContent,
    `@keyframes ${MARKER_PULSE}{0%{transform:scale(1);opacity:0.6}70%{transform:scale(1.8);opacity:0}100%{transform:scale(1.8);opacity:0}}`,
  );
});

test('ensureMarkerPulseKeyframes leaves a page that has them alone, and needs no DOM', () => {
  const doc = fakeDocument(['tt-map-pulse-style']);
  ensureMarkerPulseKeyframes(doc);
  assert.equal(doc.added.length, 0);
  // No document here (Node): a no-op, not a throw.
  ensureMarkerPulseKeyframes();
});

test('ensureMarkerPulseKeyframes uses the page it runs in when given none', () => {
  // makeMarkerIcon calls it with no argument, so it must fall back to the global document.
  const doc = fakeDocument();
  globalThis.document = doc;
  try {
    ensureMarkerPulseKeyframes();
  } finally {
    delete globalThis.document;
  }
  assert.equal(doc.added.length, 1);
});
