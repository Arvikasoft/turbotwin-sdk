// Unit tests for geoDraw.ts (ViewerPage's draw tool target, controlled vs
// uncontrolled, and the drawPath it arms). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  changeDraw,
  drawBarOf,
  drawLabel,
  drawOf,
  drawPathOf,
  finishedVertices,
  pathWrite,
  rowDraw,
  writesPath,
} from './geoDraw.ts';
import { partValues, toOverlayCoords, verticesOf } from './geoShape.ts';

const line = { twinId: 't1', propertyName: 'geoline', kind: 'line', mode: 'new' };

test('drawOf: the host draw wins when present, null included; else the page own', () => {
  assert.equal(drawOf(undefined, line), line);
  assert.equal(drawOf(undefined, null), null);
  const host = { ...line, twinId: 't2' };
  assert.equal(drawOf(host, line), host);
  assert.equal(drawOf(null, line), null, 'the host put the tool away');
});

test('changeDraw controlled: only onDrawChange, never the page state (the disarm after finish)', () => {
  const own = [];
  const calls = [];
  changeDraw(
    null,
    line,
    true,
    (d) => own.push(d),
    (d) => calls.push(d),
  );
  assert.deepEqual(own, [], 'no second, internal draw state');
  assert.deepEqual(calls, [null]);
});

test('changeDraw uncontrolled: the page state, onDrawChange notified when given', () => {
  const own = [];
  const calls = [];
  changeDraw(
    line,
    null,
    false,
    (d) => own.push(d),
    (d) => calls.push(d),
  );
  assert.deepEqual(own, [line]);
  assert.deepEqual(calls, [line]);
  changeDraw(null, line, false, (d) => own.push(d));
  assert.deepEqual(own, [line, null], 'no onDrawChange is fine');
});

test('changeDraw: putting away a tool that is not up reaches nobody', () => {
  const calls = [];
  changeDraw(
    null,
    null,
    true,
    () => calls.push('own'),
    () => calls.push('host'),
  );
  changeDraw(
    null,
    null,
    false,
    () => calls.push('own'),
    () => calls.push('host'),
  );
  assert.deepEqual(calls, []);
});

test('drawPathOf: Edit sends mode edit with the stored vertices, new mode sends none', () => {
  const stored = {
    tag: 'Polygon',
    value: {
      rings: [
        {
          positions: [
            { longitude: 0, latitude: 0, altitude: 1 },
            { longitude: 1, latitude: 0, altitude: 1 },
            { longitude: 1, latitude: 1, altitude: 1 },
            { longitude: 0, latitude: 0, altitude: 1 },
          ],
        },
      ],
    },
  };
  const coords = toOverlayCoords(verticesOf(stored));
  const edit = { ...line, kind: 'polygon', mode: 'edit', coords };
  assert.deepEqual(drawPathOf(edit, false), {
    kind: 'polygon',
    enabled: true,
    mode: 'edit',
    coords,
  });
  assert.equal(coords.length, 3, 'the open ring, no closing duplicate');
  assert.deepEqual(coords[1], { latE7: 0, lonE7: 10000000, elevMilli: 1000 });
  assert.deepEqual(drawPathOf(line, false), { kind: 'line', enabled: true });
  assert.deepEqual(drawPathOf(null, false), { kind: 'line', enabled: false });
  assert.deepEqual(drawPathOf(edit, true), { kind: 'polygon', enabled: true }, 'a footprint wins');
});

test('drawLabel names the property and its kind', () => {
  assert.equal(drawLabel({ ...line, mode: 'edit' }), 'Editing geoline (LineString)');
  assert.equal(
    drawLabel({ ...line, kind: 'polygon', propertyName: 'geopoly' }),
    'Drawing geopoly (Polygon)',
  );
  assert.equal(
    drawLabel({ ...line, propertyName: 'geomultiline', mode: 'edit', part: 1 }),
    'Editing geomultiline, part 2 (LineString)',
    'a part is named, counted from 1',
  );
});

test('finishedVertices: an unmoved vertex stored without altitude is written without one', () => {
  const stored = [
    { lat: 65.5, lon: 23.1 },
    { lat: 65.6, lon: 23.2, elev: 300 },
    { lat: 65.7, lon: 23.3 },
  ];
  const edit = { ...line, mode: 'edit', coords: toOverlayCoords(stored) };
  // The viewer hands back 0 m for the altitude-less vertices it loaded; the
  // third one was dragged and carries its ground hit.
  const drawn = [
    { lat: 65.5, lon: 23.1, elev: 0 },
    { lat: 65.6, lon: 23.2, elev: 300 },
    { lat: 65.71, lon: 23.31, elev: 412.5 },
  ];
  assert.deepEqual(finishedVertices(drawn, edit), [
    { lat: 65.5, lon: 23.1 },
    { lat: 65.6, lon: 23.2, elev: 300 },
    { lat: 65.71, lon: 23.31, elev: 412.5 },
  ]);
  assert.deepEqual(finishedVertices(drawn, line), drawn, 'a new draw keeps every pick');
});

test('drawBarOf: the page bar ends a footprint draw always, a property draw unless the host renders that bar', () => {
  assert.equal(
    drawBarOf(line, false, true),
    'draw',
    'uncontrolled or controlled without drawBar: the page bar',
  );
  assert.equal(drawBarOf(line, false, false), null, 'drawBar false: the host renders it');
  assert.equal(drawBarOf(null, true, false), 'footprint', 'a footprint draw is the page own tool');
  assert.equal(drawBarOf(null, false, true), null, 'nothing armed, no bar');
});

test('pathWrite: a pathChanged writes the value a pathDrawn of the same path writes, for the draw on screen', () => {
  const ring = [
    { lat: 65.5, lon: 23.1, elev: 10 },
    { lat: 65.6, lon: 23.2, elev: 11 },
    { lat: 65.6, lon: 23.1, elev: 12 },
    { lat: 65.5, lon: 23.1, elev: 10 },
  ];
  const poly = { ...line, propertyName: 'geopoly', kind: 'polygon' };
  const changed = { type: 'pathChanged', kind: 'polygon', coords: ring };
  const drawn = { ...changed, type: 'pathDrawn' };
  // Controlled: the host's draw; uncontrolled: the page's own. Neither report
  // goes through changeDraw, so a pathChanged leaves the tool up either way.
  for (const draw of [drawOf(poly, null), drawOf(undefined, poly)]) {
    const write = pathWrite(changed, draw);
    assert.deepEqual(write, pathWrite(drawn, draw));
    assert.equal(write.twinId, 't1');
    assert.equal(write.propertyName, 'geopoly');
    assert.equal(write.value.tag, 'Polygon');
    assert.equal(
      write.value.value.rings[0].positions.length,
      4,
      'one closed ring, not a doubled closing vertex',
    );
  }
  assert.equal(
    pathWrite(changed, drawOf(null, poly)),
    null,
    'the host put the tool away: nothing to write',
  );
  assert.equal(pathWrite(changed, drawOf(undefined, null)), null);
});

test('writesPath: every gesture is written, the same path again too; a finish its last gesture wrote is not', () => {
  const b = JSON.stringify({ twinId: 't1', propertyName: 'geoline', value: 'B' });
  // Remove a vertex (B written), undo it in Edit History (the row is back at A,
  // the viewer is re-sent A), remove the same vertex again: B again, a real change.
  assert.equal(writesPath('pathChanged', b, b), true);
  assert.equal(writesPath('pathDrawn', b, b), false, 'one Edit History entry per change');
  assert.equal(writesPath('pathDrawn', b, null), true, 'a finish with no gesture written yet');
});

test('pathWrite: a part draw writes the whole Multi* value with that part set, the others kept', () => {
  const pos = (longitude, latitude) => ({ longitude, latitude, altitude: null });
  const stored = {
    tag: 'MultiLineString',
    value: {
      lineStrings: [
        { positions: [pos(23, 65), pos(23.1, 65.1)] },
        { positions: [pos(24, 66), pos(24.1, 66.1)] },
      ],
    },
  };
  const coords = [
    { lat: 65.5, lon: 23.5, elev: 3 },
    { lat: 65.6, lon: 23.6, elev: 4 },
  ];
  const msg = { type: 'pathChanged', kind: 'line', coords };
  const edit = { ...line, propertyName: 'geomultiline', mode: 'edit', part: 1 };
  const parts = partValues(pathWrite(msg, edit, stored).value).map(verticesOf);
  assert.deepEqual(
    parts,
    [verticesOf(partValues(stored)[0]), coords],
    'part 2 replaced, part 1 kept',
  );
  const appended = pathWrite(msg, { ...edit, mode: 'new', part: 2 }, stored).value;
  assert.equal(appended.value.lineStrings.length, 3, 'the part count appends');
  assert.deepEqual(
    pathWrite(msg, { ...edit, part: 0 }, null).value,
    {
      tag: 'MultiLineString',
      value: {
        lineStrings: [
          {
            positions: [pos(23.5, 65.5), pos(23.6, 65.6)].map((p, i) => ({
              ...p,
              altitude: i + 3,
            })),
          },
        ],
      },
    },
    'an unset property gets its first part',
  );
  assert.equal(
    pathWrite(msg, line, stored).value.tag,
    'LineString',
    'no part: the property is the shape',
  );
});

test('rowDraw: an Edit row loads the vertices; a Multi* row draws the part it targets', () => {
  const line = {
    propertyName: 'geoline',
    kind: 'LineString',
    vertexCount: 2,
    vertices: [
      { lat: 65.5, lon: 23.1, elev: 1 },
      { lat: 65.6, lon: 23.2 },
    ],
  };
  assert.deepEqual(rowDraw('t1', line, 'line', 'edit'), {
    twinId: 't1',
    propertyName: 'geoline',
    kind: 'line',
    mode: 'edit',
    coords: toOverlayCoords(line.vertices),
  });
  assert.equal(rowDraw('t1', line, 'line', 'new').coords, undefined, 'a new draw starts empty');
  const multi = {
    propertyName: 'geomultiline',
    kind: 'MultiLineString',
    vertexCount: null,
    partCount: 2,
  };
  assert.equal(rowDraw('t1', multi, 'line', 'new').part, 2, 'the submenu Add: the next part');
  // A shape menu's Edit of part 1 (geoShapeMenuRows hands the part as partCount).
  const part = rowDraw('t1', { ...multi, partCount: 1, vertices: line.vertices }, 'line', 'edit');
  assert.deepEqual([part.part, part.coords.length], [1, 2]);
});

test('rowDraw: a closed line goes out closed, the first vertex repeated', () => {
  const vertices = [
    { lat: 0, lon: 0 },
    { lat: 0, lon: 1 },
    { lat: 1, lon: 1 },
  ];
  const coords = rowDraw(
    't1',
    { propertyName: 'loop', kind: 'LineString', vertexCount: 3, vertices, closed: true },
    'line',
    'edit',
  ).coords;
  assert.deepEqual(coords, toOverlayCoords([...vertices, vertices[0]]));
});
