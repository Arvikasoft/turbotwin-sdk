/**
 * `ViewerPage`'s draw tool target: which twin property the tool fills, and
 * whether it draws a new path or edits the stored one in place. Pure helpers,
 * so the controlled vs uncontrolled rule and the `drawPath` it arms are tested
 * without a renderer.
 */
import type { OverlayCoord, PathDrawMode, PathKind, PathVertex } from './protocol';
import {
  closePath,
  partKindOf,
  toOverlayCoords,
  valueOf,
  withPart,
  type GeoProperty,
  type GeoValue,
  type GeoVertex,
} from './geoShape';

/** The armed draw tool (`ViewerPage` `draw` / `onDrawChange`); null = put away. */
export interface GeoDraw {
  twinId: string;
  propertyName: string;
  /** From the model's schema, never a user choice: it decides which shape is legal. */
  kind: PathKind;
  /** `'edit'` loads `coords` with a handle per vertex; `'new'` draws from nothing. */
  mode: PathDrawMode;
  /** `mode: 'edit'`: the vertices the viewer edits, wire units
   *  (`geoShape.toOverlayCoords`). A changed list re-arms the viewer on it,
   *  unless it is the path the viewer last reported (`pathChanged`), which
   *  it shows already: a host may pass back what it wrote from that report. */
  coords?: OverlayCoord[];
  /** A part of a Multi* property (its index; the part count appends a new
   *  one): the tool draws or edits that one part as a single shape, and each
   *  write is the whole value with that part set (`geoShape.withPart`).
   *  Absent: the property is the shape. */
  part?: number;
}

/** The draw on screen: the host's when it owns it (controlled, `null` = none),
 *  else the page's own. */
export function drawOf(host: GeoDraw | null | undefined, own: GeoDraw | null): GeoDraw | null {
  return host !== undefined ? host : own;
}

/** Route a draw change. Controlled: only `onChange`, never the page's own
 *  state, so the host and the page cannot disagree on whether the tool is up.
 *  Uncontrolled: the page's own state, `onChange` as a notification. Putting
 *  away a tool that is not up is dropped, so it never reaches the host. */
export function changeDraw(
  next: GeoDraw | null,
  current: GeoDraw | null,
  controlled: boolean,
  setOwn: (d: GeoDraw | null) => void,
  onChange?: (d: GeoDraw | null) => void,
): void {
  if (next === null && current === null) return;
  if (!controlled) setOwn(next);
  onChange?.(next);
}

/** The `drawPath` prop for the draw (or a footprint draw, which wins). */
export function drawPathOf(
  draw: GeoDraw | null,
  footprint: boolean,
): { kind: PathKind; enabled: boolean; mode?: PathDrawMode; coords?: OverlayCoord[] } {
  if (footprint) return { kind: 'polygon', enabled: true };
  if (!draw) return { kind: 'line', enabled: false };
  if (draw.mode === 'edit') {
    return { kind: draw.kind, enabled: true, mode: 'edit', coords: draw.coords ?? [] };
  }
  return { kind: draw.kind, enabled: true };
}

/** What the page writes for a path the viewer reported, on a finish
 *  (`pathDrawn`) or after a gesture (`pathChanged`, level 27): the draw's
 *  property and its whole Geospatial value. Null with no draw up. Both
 *  reports write the same value; only a finish puts the tool away. A part
 *  draw (`draw.part`) writes `stored`, the property's value now, with that
 *  part set. */
export function pathWrite(
  msg: { kind: PathKind; coords: readonly PathVertex[] },
  draw: GeoDraw | null,
  stored?: GeoValue | null,
): { twinId: string; propertyName: string; value: GeoValue } | null {
  if (!draw) return null;
  // Altitude carries the picked ground elevation rather than being dropped (a
  // haul road's grade is the point). One outer ring, no holes.
  const kind = msg.kind === 'polygon' ? 'Polygon' : 'LineString';
  const vertices = finishedVertices(msg.coords, draw);
  return {
    twinId: draw.twinId,
    propertyName: draw.propertyName,
    value:
      draw.part == null
        ? valueOf(kind, vertices)
        : withPart(stored, `Multi${kind}`, draw.part, vertices),
  };
}

/** Whether the page writes a reported path, `key` being its write
 *  (`pathWrite`, serialised) and `lastWrite` the page's last one. Every
 *  `pathChanged` is written: the viewer reports only a real change, and the
 *  same path as an earlier write is a real change again once the row moved
 *  meanwhile (an undo, another user). A finish is not, when its last gesture
 *  already wrote that path (one Edit History entry per change). */
export function writesPath(
  report: 'pathDrawn' | 'pathChanged',
  key: string,
  lastWrite: string | null,
): boolean {
  return report === 'pathChanged' || key !== lastWrite;
}

/** "Editing geoline (LineString)", "Drawing geopoly (Polygon)", "Editing
 *  geomultiline, part 2 (LineString)": the Cancel / Finish bar's label. */
export function drawLabel(draw: GeoDraw): string {
  const verb = draw.mode === 'edit' ? 'Editing' : 'Drawing';
  const part = draw.part != null ? `, part ${draw.part + 1}` : '';
  return `${verb} ${draw.propertyName}${part} (${draw.kind === 'polygon' ? 'Polygon' : 'LineString'})`;
}

/** What the page's own Cancel / Finish bar is for: a footprint draw (always
 *  the page's own tool), the twin-property draw unless the host renders that
 *  bar itself (`drawBar: false`), or nothing. */
export function drawBarOf(
  draw: GeoDraw | null,
  footprint: boolean,
  drawBar: boolean,
): 'footprint' | 'draw' | null {
  if (footprint) return 'footprint';
  return draw && drawBar ? 'draw' : null;
}

/** The finished path to write. In edit mode a vertex the stored value had no
 *  altitude for, left where it was, gets no altitude again: the viewer loads
 *  it on the ground datum and reports that height back, and writing it would
 *  turn "no altitude" into a stored height the user never chose.
 *
 *  A Ctrl-drag lift keeps lat/lon, so a lift of such a vertex is dropped too.
 *  Telling the two apart needs the viewer to flag unmoved vertices in
 *  `PathVertex`, which the protocol does not have yet. */
export function finishedVertices(coords: readonly PathVertex[], draw: GeoDraw): GeoVertex[] {
  const key = (latE7: number, lonE7: number) => `${latE7},${lonE7}`;
  const flat = new Set(
    (draw.mode === 'edit' ? (draw.coords ?? []) : [])
      .filter((c) => c.elevMilli == null)
      .map((c) => key(c.latE7, c.lonE7)),
  );
  if (flat.size === 0) return [...coords];
  return coords.map((v) =>
    flat.has(key(Math.round(v.lat * 1e7), Math.round(v.lon * 1e7)))
      ? { lat: v.lat, lon: v.lon }
      : v,
  );
}

/** The draw a Geospatial row arms for `prop` (`geoMenuRows`' `onDraw`):
 *  edit mode loads the property's vertices (a closed line's closed), and a Multi* row draws part
 *  `partCount`, the part the row targets (the next one for the submenu's
 *  Add, the right-clicked one for a shape menu's Edit). */
export function rowDraw(
  twinId: string,
  prop: GeoProperty,
  kind: PathKind,
  mode: PathDrawMode,
): GeoDraw {
  const next: GeoDraw = { twinId, propertyName: prop.propertyName, kind, mode };
  // A closed line goes out as stored, first vertex repeated (protocol level 30).
  if (mode === 'edit') next.coords = toOverlayCoords(closePath(prop.vertices ?? [], prop.closed));
  if (partKindOf(prop.kind)) next.part = prop.partCount ?? 0;
  return next;
}
