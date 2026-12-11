/**
 * The one converter between a DTDL Geospatial value (`GeospatialValue`, the
 * inner tagged union of a `complex_property` row's `{ tag: 'Geospatial' }`
 * value) and vertex lists. Every scene reads and writes through it: the 3D
 * draw tool, the map's shapes, the details panel's editor.
 *
 * It READS all six variants (`partsOf`) and WRITES the three a scene can
 * author (`valueOf`: Point, LineString, one-ring Polygon). A Multi* value is a
 * list of such parts (`partValues`), each authored with the single-shape tool
 * of its kind and written back into the whole value (`withPart`,
 * `withoutPart`). Polygon holes stay JSON-only.
 */
import { cumulativeM } from './lineOfSight';
import type { OverlayCoord, PathDrawMode, PathKind, SetGeoHighlightMessage } from './protocol';
import type { MenuSubItem } from './TwinMenu';
import {
  isClosedPath,
  partsOf,
  type GeoPosition,
  type GeoValue,
  type GeoVertex,
} from './map/geoValue';

export { isClosedPath };

// The value types and their reader live in ./map/geoValue, which has no MUI, so
// the `./map` entry can use them; this module keeps exporting them.
export { partsOf };
export type { GeoPosition, GeoValue, GeoVertex };

export type GeoKind =
  | 'Point'
  | 'MultiPoint'
  | 'LineString'
  | 'MultiLineString'
  | 'Polygon'
  | 'MultiPolygon';

/** The kinds a scene can author. */
export type AuthorableGeoKind = 'Point' | 'LineString' | 'Polygon';

/** One geospatial property of a twin's model: its kind from the schema, and
 *  how many vertices its value has (`verticesOf`; null when unset or Multi*). */
export interface GeoProperty {
  propertyName: string;
  kind: GeoKind;
  vertexCount: number | null;
  /** The value's vertices (`verticesOf`), what an in-place edit starts from.
   *  Omit and a filled property can only be redrawn. */
  vertices?: readonly GeoVertex[] | null;
  /** A Multi* property's part count (`partValues` of its value), null or
   *  absent when unset. The menu row adds a part at this index. */
  partCount?: number | null;
  /** A Multi* property's parts' vertices (`verticesOf` of each of
   *  `partValues`), what an in-place edit of one part starts from
   *  (`geoShapeMenuRows`). Omit and a part can only be redrawn. */
  parts?: readonly (readonly GeoVertex[] | null)[] | null;
  /** A closed LineString (`isClosedLine`): `vertices` are open, one per
   *  distinct vertex, and a write appends the closing copy. */
  closed?: boolean;
  /** Which of `parts` are closed lines, by index; absent when none is. */
  closedParts?: readonly boolean[] | null;
}

const position = (v: GeoVertex): GeoPosition => ({
  longitude: v.lon,
  latitude: v.lat,
  altitude: v.elev ?? null,
});

/** Whether `value` is a closed LineString (`isClosedPath`): a loop, never an
 *  area. `A, B, A` is an out and back line, not closed. */
export function isClosedLine(value: GeoValue | null | undefined): boolean {
  return value?.tag === 'LineString' && isClosedPath(partsOf(value)[0] ?? []);
}

/** `vertices` with the closing copy of the first appended when `closed`: a
 *  closed line as stored and as the viewer's `drawPath` carries it. */
export function closePath<T>(vertices: readonly T[], closed: boolean | undefined): T[] {
  return closed && vertices.length > 0 ? [...vertices, vertices[0]] : [...vertices];
}

/** The vertices a scene edits: a Point's one, a LineString's, a Polygon's outer
 *  ring OPEN (no closing duplicate, whether or not the stored ring had one).
 *  A closed LineString (`isClosedLine`) is opened the same way. Null for the
 *  Multi* kinds and for no value. */
export function verticesOf(value: GeoValue | null | undefined): GeoVertex[] | null {
  if (value?.tag !== 'Point' && value?.tag !== 'LineString' && value?.tag !== 'Polygon') {
    return null;
  }
  const outer = partsOf(value)[0] ?? [];
  if (value.tag === 'LineString') return isClosedLine(value) ? outer.slice(0, -1) : outer;
  if (value.tag !== 'Polygon') return outer;
  const first = outer[0];
  const last = outer[outer.length - 1];
  return outer.length > 1 && first.lat === last.lat && first.lon === last.lon
    ? outer.slice(0, -1)
    : outer;
}

/** A polygon ring closed (last = first) and counter-clockwise in lon/lat, the
 *  RFC 7946 exterior winding. Rather than ask which way to click, measure it
 *  and flip: the shoelace sign is the whole test, and a clockwise ring is the
 *  likelier accident. Open or closed input, same result. */
export function closedCcwRing<T extends { lat: number; lon: number }>(ring: readonly T[]): T[] {
  let out = [...ring];
  const area = out.reduce((a, p, i) => {
    const q = out[(i + 1) % out.length];
    return a + (p.lon * q.lat - q.lon * p.lat);
  }, 0);
  if (area < 0) out = out.reverse();
  const first = out[0];
  const last = out[out.length - 1];
  if (first && last && (first.lat !== last.lat || first.lon !== last.lon)) out.push(first);
  return out;
}

/** The value a scene writes for `vertices`. A Point takes the first vertex; a
 *  Polygon is one closed counter-clockwise outer ring; a LineString is written
 *  as given, with the exact copy of the first vertex appended for `closed`.
 *  A missing altitude is stored as none. */
export function valueOf(
  kind: AuthorableGeoKind,
  vertices: readonly GeoVertex[],
  opts?: { closed?: boolean },
): GeoValue {
  switch (kind) {
    case 'Point':
      return { tag: 'Point', value: { coordinates: position(vertices[0]) } };
    case 'LineString':
      return {
        tag: 'LineString',
        value: { coordinates: closePath(vertices, opts?.closed).map(position) },
      };
    case 'Polygon':
      return {
        tag: 'Polygon',
        value: { rings: [{ positions: closedCcwRing(vertices).map(position) }] },
      };
  }
}

/** One twin property's stored Geospatial value among `complex_property`
 *  rows (`db.complex_property.iter()`), null when unset or not geospatial:
 *  the value a part write is composed into. */
export function storedGeoValue(
  rows: Iterable<{ twinId: string; name: string; value: { tag: string; value?: unknown } }>,
  twinId: string,
  propertyName: string,
): GeoValue | null {
  for (const cp of rows) {
    if (cp.twinId !== twinId || cp.name !== propertyName) continue;
    return cp.value.tag === 'Geospatial' ? (cp.value.value as GeoValue) : null;
  }
  return null;
}

/** The single-shape kind of one part of a Multi* kind (MultiPoint: Point,
 *  MultiLineString: LineString, MultiPolygon: Polygon); null for the rest. */
export function partKindOf(kind: GeoKind): AuthorableGeoKind | null {
  switch (kind) {
    case 'MultiPoint':
      return 'Point';
    case 'MultiLineString':
      return 'LineString';
    case 'MultiPolygon':
      return 'Polygon';
    default:
      return null;
  }
}

/** Each part of a Multi* value as its own single-shape value (a MultiPolygon
 *  part keeps its holes), in order; [] for the other kinds and for no value.
 *  Unlike `partsOf`, which lists every ring for the renderers, index i here
 *  is part i of `withPart` and `withoutPart`. */
export function partValues(value: GeoValue | null | undefined): GeoValue[] {
  switch (value?.tag) {
    case 'MultiPoint':
      return value.value.coordinates.map((coordinates) => ({
        tag: 'Point',
        value: { coordinates },
      }));
    case 'MultiLineString':
      return value.value.lineStrings.map((l) => ({
        tag: 'LineString',
        value: { coordinates: l.positions },
      }));
    case 'MultiPolygon':
      return value.value.polygons.map((p) => ({ tag: 'Polygon', value: { rings: p.rings } }));
    default:
      return [];
  }
}

/** A Multi* `kind` value from its parts (single-shape values of the part kind). */
function multiOf(kind: GeoKind, parts: readonly GeoValue[]): GeoValue {
  switch (kind) {
    case 'MultiPoint':
      return {
        tag: 'MultiPoint',
        value: {
          coordinates: parts.flatMap((p) => (p.tag === 'Point' ? [p.value.coordinates] : [])),
        },
      };
    case 'MultiLineString':
      return {
        tag: 'MultiLineString',
        value: {
          lineStrings: parts.flatMap((p) =>
            p.tag === 'LineString' ? [{ positions: p.value.coordinates }] : [],
          ),
        },
      };
    case 'MultiPolygon':
      return {
        tag: 'MultiPolygon',
        value: {
          polygons: parts.flatMap((p) => (p.tag === 'Polygon' ? [{ rings: p.value.rings }] : [])),
        },
      };
    default:
      throw new Error(`${kind} has no parts`);
  }
}

/** The parts of `value` as a `kind` value holds them: none when it is unset or another kind. */
const storedParts = (value: GeoValue | null | undefined, kind: GeoKind): GeoValue[] =>
  value?.tag === kind ? partValues(value) : [];

/** The whole Multi* `kind` value with part `index` set to `vertices`: replaced,
 *  or appended when `index` is the part count (a new part; past it appends
 *  too). The part is written as `valueOf` writes its single-shape kind (a
 *  MultiPoint part is the first vertex, a polygon part one closed
 *  counter-clockwise outer ring, a line part closed with `opts.closed`), and
 *  a replaced polygon part keeps its holes. `value` unset or of another kind
 *  counts as no parts. */
export function withPart(
  value: GeoValue | null | undefined,
  kind: GeoKind,
  index: number,
  vertices: readonly GeoVertex[],
  opts?: { closed?: boolean },
): GeoValue {
  const partKind = partKindOf(kind);
  if (!partKind) throw new Error(`${kind} has no parts`);
  const parts = storedParts(value, kind);
  let part = valueOf(partKind, vertices, opts);
  const old = parts[index];
  if (part.tag === 'Polygon' && old?.tag === 'Polygon') {
    part = { tag: 'Polygon', value: { rings: [part.value.rings[0], ...old.value.rings.slice(1)] } };
  }
  parts[Math.min(index, parts.length)] = part;
  return multiOf(kind, parts);
}

/** The whole Multi* `kind` value without part `index` (an index past the end changes nothing). */
export function withoutPart(
  value: GeoValue | null | undefined,
  kind: GeoKind,
  index: number,
): GeoValue {
  return multiOf(
    kind,
    storedParts(value, kind).filter((_, i) => i !== index),
  );
}

/** The single shape a snap or sample targets: a single-shape value whole,
 *  part `part` of a Multi* one; null when `stored` is not `kind` or the part
 *  does not exist. */
function shapeOf(
  stored: GeoValue | null | undefined,
  kind: GeoKind,
  part: number | null,
): GeoValue | null {
  if (stored?.tag !== kind) return null;
  if (!partKindOf(kind)) return stored;
  return part == null ? null : (partValues(stored)[part] ?? null);
}

/** A single-shape value with each of its position lists (a Point's one, a
 *  LineString's, each Polygon ring) replaced by `f` of it, in order. */
function mapPositionLists(v: GeoValue, f: (ps: GeoPosition[]) => GeoPosition[]): GeoValue {
  switch (v.tag) {
    case 'Point':
      return { tag: 'Point', value: { coordinates: f([v.value.coordinates])[0] } };
    case 'LineString':
      return { tag: 'LineString', value: { coordinates: f(v.value.coordinates) } };
    case 'Polygon':
      return {
        tag: 'Polygon',
        value: { rings: v.value.rings.map((r) => ({ positions: f(r.positions) })) },
      };
    default:
      throw new Error(`${v.tag} has parts`);
  }
}

/** Whether a position list ends on a copy of its first position (lat and lon). */
const endsOnFirst = (ps: readonly GeoPosition[]) =>
  ps.length > 1 &&
  ps[0].latitude === ps[ps.length - 1].latitude &&
  ps[0].longitude === ps[ps.length - 1].longitude;

/** A position list without its closing copy of the first position. */
const openList = (ps: GeoPosition[]) => (endsOnFirst(ps) ? ps.slice(0, -1) : ps);

/** The points "Snap to ground" samples for a shape: every vertex of a single
 *  shape (`part` ignored), or of part `part` of a Multi* `kind` value, every
 *  ring of a polygon, without the closing copy of a ring's first vertex (it
 *  takes the first one's height in `withElevations`). Null when `stored` has
 *  no such shape. */
export function groundSamplePoints(
  stored: GeoValue | null | undefined,
  kind: GeoKind,
  part: number | null,
): GeoVertex[] | null {
  const shape = shapeOf(stored, kind, part);
  if (!shape) return null;
  const out: GeoVertex[] = [];
  mapPositionLists(shape, (ps) => {
    for (const p of openList(ps)) out.push({ lat: p.latitude, lon: p.longitude });
    return ps;
  });
  return out;
}

/** The whole `kind` value with the shape `groundSamplePoints` lists (a single
 *  shape, or part `part` of a Multi* value) at heights `elevs`, one per listed
 *  point and in that order; a closing vertex takes its ring's first height.
 *  A null height stores the point without one, so the viewer draws it on the
 *  ground. Latitudes and longitudes are kept, and every other part is unchanged.
 *  Throws when there is no such shape or `elevs` has the wrong length. */
export function withElevations(
  stored: GeoValue | null | undefined,
  kind: GeoKind,
  part: number | null,
  elevs: readonly (number | null)[],
): GeoValue {
  const shape = shapeOf(stored, kind, part);
  if (!stored || !shape) throw new Error(`No ${kind} shape to snap`);
  let i = 0;
  const snapped = mapPositionLists(shape, (ps) => {
    const first = i;
    const out = openList(ps).map((p) => ({ ...p, altitude: elevs[i++] }));
    return endsOnFirst(ps) ? [...out, { ...ps[ps.length - 1], altitude: elevs[first] }] : out;
  });
  if (i !== elevs.length) throw new Error(`${elevs.length} heights for ${i} points`);
  if (shape === stored) return snapped;
  const parts = partValues(stored);
  parts[part!] = snapped;
  return multiOf(kind, parts);
}

/** `withElevations` on `fresh`, the value read again once the heights are in,
 *  when its shape still has the points that were sampled (`sampled`, from
 *  `groundSamplePoints`). Null when the shape changed meanwhile (an edit, a
 *  removed part, another user's write): writing the old copy would revert it. */
export function snappedIfUnchanged(
  fresh: GeoValue | null | undefined,
  kind: GeoKind,
  part: number | null,
  sampled: readonly GeoVertex[],
  elevs: readonly (number | null)[],
): GeoValue | null {
  const now = groundSamplePoints(fresh, kind, part);
  const same =
    now?.length === sampled.length &&
    now.every((p, i) => p.lat === sampled[i].lat && p.lon === sampled[i].lon);
  return same ? withElevations(fresh, kind, part, elevs) : null;
}

/** What "Snap to ground" does with the points that found no ground: `fill`
 *  gives each the height interpolated by distance along its line or ring
 *  between the nearest snapped points on either side (around the ring for a
 *  closed one; past the first or last snapped point of an open line, that
 *  point's height); `keep` leaves each as it is: at its stored height, or
 *  with none (drawn on the ground) when it has none. */
export type SnapMissMode = 'fill' | 'keep';

/** The heights to write for the shape `groundSamplePoints` lists, given the
 *  sampled `elevs` (null where a point found no ground) and what to do with
 *  those misses (`SnapMissMode`); null in the result is a point left without
 *  a height (`keep` of a point that has none). Null when `fill` cannot give
 *  every point a height: a line or ring with no snapped point. */
export function resolveSnapMisses(
  stored: GeoValue | null | undefined,
  kind: GeoKind,
  part: number | null,
  elevs: readonly (number | null)[],
  mode: SnapMissMode,
): (number | null)[] | null {
  const shape = shapeOf(stored, kind, part);
  if (!shape) return null;
  const out: (number | null)[] = [];
  let i = 0;
  let ok = true;
  mapPositionLists(shape, (ps) => {
    const open = openList(ps);
    const es = elevs.slice(i, i + open.length);
    i += open.length;
    const heights =
      mode === 'keep'
        ? es.map((e, j) => e ?? open[j].altitude ?? null)
        : fillAlong(
            open.map((p) => ({ lat: p.latitude, lon: p.longitude })),
            es,
            endsOnFirst(ps),
          );
    if (!heights || (mode === 'fill' && heights.some((h) => h == null))) ok = false;
    else out.push(...heights);
    return ps;
  });
  return ok && i === elevs.length ? out : null;
}

/** `es` with each null replaced by the height interpolated by distance along
 *  `pts` between the nearest non-null neighbours (around the list when
 *  `ring`, else the nearest one past either end). Null without any height. */
function fillAlong(
  pts: readonly GeoVertex[],
  es: readonly (number | null)[],
  ring: boolean,
): number[] | null {
  const hits = es.flatMap((e, j) => (e == null ? [] : [j]));
  if (hits.length === 0) return null;
  const n = pts.length;
  const cum = cumulativeM(pts);
  const total = ring ? cum[n - 1] + cumulativeM([pts[n - 1], pts[0]])[1] : cum[n - 1];
  const along = (from: number, to: number) => {
    const d = cum[to] - cum[from];
    return ring && d < 0 ? d + total : d;
  };
  return es.map((e, j) => {
    if (e != null) return e;
    let prev = hits.filter((h) => h < j).pop();
    let next = hits.find((h) => h > j);
    if (ring) {
      prev ??= hits[hits.length - 1];
      next ??= hits[0];
    }
    if (prev == null) return es[next!]!;
    if (next == null) return es[prev]!;
    const a = along(prev, j);
    const b = along(j, next);
    const t = a + b > 0 ? a / (a + b) : 0;
    return es[prev]! + t * (es[next]! - es[prev]!);
  });
}

/** A batch "Snap to ground" an agent asks the viewer for (Turbot's
 *  `snap_to_ground`): every geo shape of `twinIds`, or of `propertyName` only.
 *  `misses` answers the miss question in advance; `ask` (the default) shows
 *  it. A new `id` is a new request. */
export interface SnapRequest {
  id: string;
  twinIds: string[];
  propertyName?: string | null;
  misses?: SnapMissMode | 'ask';
}

/** Most shapes one batch snaps: one request must not freeze the viewer. */
export const MAX_SNAP_BATCH_SHAPES = 500;

/** One stored geo property a batch "Snap to ground" snaps: its kind, and each
 *  shape of it (`[null]` for a single shape, every part index of a Multi*). */
export interface SnapTarget {
  twinId: string;
  propertyName: string;
  kind: GeoKind;
  parts: (number | null)[];
}

/** Every stored geospatial value of `twinIds` (only `propertyName` when
 *  given), in `twinIds` order then row order: what a batch snap visits. An
 *  empty Multi* value has no shape and is left out. */
export function batchSnapTargets(
  rows: Iterable<{ twinId: string; name: string; value: { tag: string; value?: unknown } }>,
  twinIds: readonly string[],
  propertyName?: string | null,
): SnapTarget[] {
  const byTwin = new Map<string, SnapTarget[]>(twinIds.map((id) => [id, []]));
  for (const r of rows) {
    const list = byTwin.get(r.twinId);
    if (!list || r.value.tag !== 'Geospatial' || (propertyName && r.name !== propertyName))
      continue;
    const geo = r.value.value as GeoValue | undefined;
    if (!geo) continue;
    const kind = geo.tag as GeoKind;
    const parts = partKindOf(kind) ? partValues(geo).map((_, i) => i) : [null];
    if (parts.length) list.push({ twinId: r.twinId, propertyName: r.name, kind, parts });
  }
  return [...byTwin.values()].flat();
}

/** `fresh` with each listed part's vertices at its heights, one write for a
 *  property several of whose parts were snapped. Null when any part's
 *  positions moved since they were sampled (`snappedIfUnchanged`). */
export function snappedPartsIfUnchanged(
  fresh: GeoValue | null | undefined,
  kind: GeoKind,
  parts: readonly {
    part: number | null;
    sampled: readonly GeoVertex[];
    heights: readonly (number | null)[];
  }[],
): GeoValue | null {
  let value: GeoValue | null = fresh ?? null;
  for (const p of parts) {
    value = snappedIfUnchanged(value, kind, p.part, p.sampled, p.heights);
    if (!value) return null;
  }
  return value;
}

/** "12" when every sampled point found ground, else "9 of 12": the count a
 *  "Snap to ground" success message names. */
export function snappedCount(elevs: readonly (number | null)[]): string {
  const hits = elevs.filter((e) => e != null).length;
  return hits < elevs.length ? `${hits} of ${elevs.length}` : `${elevs.length}`;
}

/** Float vertices to the viewer's integer wire units (`drawPath` / `setOverlay`
 *  coords). No altitude, no `elevMilli`. */
export function toOverlayCoords(vertices: readonly GeoVertex[]): OverlayCoord[] {
  return vertices.map((v) => ({
    latE7: Math.round(v.lat * 1e7),
    lonE7: Math.round(v.lon * 1e7),
    ...(v.elev != null && { elevMilli: Math.round(v.elev * 1000) }),
  }));
}

/** A path as the viewer shows it, for "is this the path it already has":
 *  kind and positions at wire precision (`latE7`, `lonE7`). A polygon's ring
 *  is taken open, from any start and in either direction, so the closed ring
 *  the viewer reports and the value `valueOf` stored from it (wound
 *  counter-clockwise) give the same key. Heights are left out, so a change of
 *  heights alone gives the same key. `TwinViewerHost` therefore does not send
 *  an edit `drawPath` that differs from the viewer's last report only in
 *  heights, and the viewer's handles keep the old heights. Heights cannot
 *  simply be added: the value written back drops the ground height of a
 *  vertex stored without altitude, so the echo of the viewer's own report
 *  carries fewer heights than the report did. */
export function pathKey(
  kind: PathKind,
  coords: readonly { latE7: number; lonE7: number }[],
): string {
  let pts = coords.map((c) => `${c.latE7},${c.lonE7}`);
  if (kind !== 'polygon') return `line:${pts.join(';')}`;
  if (pts.length > 1 && pts[0] === pts[pts.length - 1]) pts = pts.slice(0, -1);
  // Each direction rotated to start at its least vertex; the lesser of the two.
  const from = (ring: string[]) => {
    const i = ring.indexOf([...ring].sort()[0]);
    return [...ring.slice(i), ...ring.slice(0, i)].join(';');
  };
  const a = from(pts);
  const b = from([...pts].reverse());
  return `polygon:${a < b ? a : b}`;
}

/** The draw tool's kind for a property kind; null where the tool has none. */
export function pathKindOf(kind: GeoKind): PathKind | null {
  return kind === 'LineString' ? 'line' : kind === 'Polygon' ? 'polygon' : null;
}

/** "LineString · 5 vertices", "Polygon · not set": a kind and a vertex count
 *  (null = not set). For a host that knows the count but not the value. */
export function describeVertices(kind: GeoKind, count: number | null): string {
  if (count == null) return `${kind} · not set`;
  return `${kind} · ${count} ${count === 1 ? 'vertex' : 'vertices'}`;
}

/** The one label for a geospatial value, shared by menus, rows and toasts:
 *  "LineString · 5 vertices", "LineString · closed · 3 vertices" (distinct
 *  vertices), "Polygon · not set", "MultiPolygon · 2 parts",
 *  "Point · 65.52, 23.10" (lat, lon). `kind` names an unset value. */
export function describe(value: GeoValue | null | undefined, kind: GeoKind): string {
  if (!value) return `${kind} · not set`;
  switch (value.tag) {
    case 'Point': {
      const { latitude, longitude } = value.value.coordinates;
      return `Point · ${latitude.toFixed(2)}, ${longitude.toFixed(2)}`;
    }
    case 'LineString': {
      const label = describeVertices(value.tag, verticesOf(value)!.length);
      return isClosedLine(value) ? label.replace(' · ', ' · closed · ') : label;
    }
    case 'Polygon':
      return describeVertices(value.tag, verticesOf(value)!.length);
    case 'MultiPoint':
      return parts(value.tag, value.value.coordinates.length);
    case 'MultiLineString':
      return parts(value.tag, value.value.lineStrings.length);
    case 'MultiPolygon':
      return parts(value.tag, value.value.polygons.length);
  }
}

const parts = (kind: GeoKind, n: number) => `${kind} · ${n} ${n === 1 ? 'part' : 'parts'}`;

type DrawFn = (prop: GeoProperty, kind: PathKind, mode: PathDrawMode) => void;

/** What the Geospatial submenu's rows can remove, as each row's trailing
 *  delete button (`MenuSubItem.remove`), and what hovering a row lights up.
 *  Omit one and no row offers it. */
export interface GeoMenuRemoves {
  /** "Remove part N" on each part row of a Multi* property. */
  onRemovePart?: (prop: GeoProperty, part: number) => void;
  /** "Delete value" on a set single-shape or Point row. */
  onDeleteValue?: (prop: GeoProperty) => void;
  /** The pointer entered (`on`) or left a row (`MenuSubItem.hover`): a
   *  single-shape, Point or Multi* row stands for its property (`part`
   *  null, every part), a nested part row for that part. An Add row stands
   *  for nothing. */
  onHover?: (prop: GeoProperty, part: number | null, on: boolean) => void;
}

/** A twin's geospatial property, or one part of it, lit in the viewer's
 *  hover colour (`TwinViewerHost` / `ViewerPage` `geoHighlight`): `part`
 *  null or absent = every part of the property. */
export interface GeoHighlight {
  twinId: string;
  propertyName: string;
  part?: number | null;
}

/** The `setGeoHighlight` message (level 29) for `highlight`; null clears. */
export function geoHighlightMessage(highlight: GeoHighlight | null): SetGeoHighlightMessage {
  if (!highlight) return { type: 'setGeoHighlight' };
  const { twinId, propertyName, part } = highlight;
  return { type: 'setGeoHighlight', twinId, propertyName, ...(part != null && { part }) };
}

/** `row` with `hover` reporting `prop` and `part` to `onHover`. */
const hovering = (
  row: MenuSubItem,
  prop: GeoProperty,
  part: number | null,
  onHover: GeoMenuRemoves['onHover'],
): MenuSubItem => (onHover ? { ...row, hover: (on) => onHover(prop, part, on) } : row);

/** Part `part` of a Multi* property as the single shape it is (its row, its
 *  line), and as the property its row arms: `partCount` set to that part (the
 *  index a host draws or picks) with the part's vertices; none and it redraws. */
function partOf(prop: GeoProperty, partKind: AuthorableGeoKind, part: number) {
  const vertices = prop.parts?.[part];
  const shape: GeoProperty = {
    propertyName: prop.propertyName,
    kind: partKind,
    vertexCount: vertices?.length ?? 0,
    ...(vertices && { vertices }),
  };
  const target: GeoProperty = {
    ...prop,
    partCount: part,
    vertices: vertices ?? null,
    vertexCount: vertices?.length ?? null,
    ...(prop.closedParts?.[part] && { closed: true }),
  };
  return { shape, target };
}

/** The one row of a single-shape or Point property (see `geoMenuRows`), with
 *  "Delete value" when it is set and `onDeleteValue` is given. */
function shapeRow(
  p: GeoProperty,
  onDraw: DrawFn,
  editInPlace: boolean,
  onPick: ((prop: GeoProperty) => void) | undefined,
  onDeleteValue?: (prop: GeoProperty) => void,
): MenuSubItem {
  const row = {
    key: p.propertyName,
    label: p.propertyName,
    ...(onDeleteValue &&
      p.vertexCount != null && { remove: { label: 'Delete value', run: () => onDeleteValue(p) } }),
  };
  const kind = pathKindOf(p.kind);
  if (kind) {
    const meta = describeVertices(p.kind, p.vertexCount);
    const draw = (verb: string, note?: string) => ({
      ...row,
      meta: note ? `${meta} · ${note}` : meta,
      verb,
      run: () => onDraw(p, kind, 'new'),
    });
    if (p.vertexCount == null) return draw('Draw');
    // A host that gives no vertices cannot be edited in place: redraw only.
    if (!p.vertices) return draw('Redraw');
    if (!editInPlace) return draw('Redraw', 'Viewer too old to edit in place');
    return { ...row, meta, verb: 'Edit', run: () => onDraw(p, kind, 'edit') };
  }
  if (onPick) {
    const at = p.vertices?.[0];
    const meta = at ? describe(valueOf('Point', [at]), 'Point') : describeVertices('Point', null);
    return {
      ...row,
      meta: p.vertexCount != null && !at ? 'Point · set' : meta,
      verb: 'Pick',
      run: () => onPick(p),
    };
  }
  // Without `onPick`: listed, greyed, saying where it is set instead.
  const state = p.vertexCount == null ? 'not set' : 'set';
  return disabledPick(p, `Point · ${state}, edit in the details panel`);
}

const disabledPick = (p: GeoProperty, meta: string): MenuSubItem => ({
  key: p.propertyName,
  label: p.propertyName,
  meta,
  verb: 'Pick',
  disabled: true,
  run: () => {},
});

/** A Multi* property's Add row (labelled with the property, as the shape
 *  menu's "Add part" takes it): Add draws the next part, a MultiPoint picks
 *  it, a MultiPoint without `onPick` is greyed. */
function addRow(
  p: GeoProperty,
  partKind: AuthorableGeoKind,
  onDraw: DrawFn,
  onPick: ((prop: GeoProperty) => void) | undefined,
): MenuSubItem {
  const meta = p.partCount == null ? `${p.kind} · not set` : parts(p.kind, p.partCount);
  const pathKind = pathKindOf(partKind);
  const row = { key: p.propertyName, label: p.propertyName, meta };
  if (pathKind) return { ...row, verb: 'Add', run: () => onDraw(p, pathKind, 'new') };
  if (onPick) return { ...row, verb: 'Pick', run: () => onPick(p) };
  return disabledPick(p, `${meta}, edit in the details panel`);
}

/** One property's row of the Geospatial submenu. A Multi* property with
 *  `parts` is a row that opens its parts (`MenuSubItem.items`): a row per
 *  part, then "Add part" ("Pick new point"); without parts, or greyed, it is
 *  its Add row. */
function propertyRow(
  p: GeoProperty,
  onDraw: DrawFn,
  editInPlace: boolean,
  onPick: ((prop: GeoProperty) => void) | undefined,
  removes: GeoMenuRemoves,
): MenuSubItem {
  const partKind = partKindOf(p.kind);
  const { onHover } = removes;
  if (!partKind)
    return hovering(
      shapeRow(p, onDraw, editInPlace, onPick, removes.onDeleteValue),
      p,
      null,
      onHover,
    );
  const add = addRow(p, partKind, onDraw, onPick);
  const n = p.parts?.length ?? 0;
  if (add.disabled || n === 0) return add;
  const noun = partKind === 'Point' ? 'point' : 'part';
  const partRows = Array.from({ length: n }, (_, i): MenuSubItem => {
    // Armed exactly as the shape menu arms a part (`geoShapeMenuRows`).
    const { shape, target } = partOf(p, partKind, i);
    const r = shapeRow(
      shape,
      (_p, kind, mode) => onDraw(target, kind, mode),
      editInPlace,
      onPick && (() => onPick(target)),
    );
    const { onRemovePart } = removes;
    const row: MenuSubItem = {
      ...r,
      key: `${p.propertyName}#${i}`,
      label: `${noun} ${i + 1}`,
      ...(onRemovePart && {
        remove: { label: `Remove ${noun} ${i + 1}`, run: () => onRemovePart(p, i) },
      }),
    };
    return hovering(row, p, i, onHover);
  });
  const count = p.partCount ?? n;
  const multi: MenuSubItem = {
    key: p.propertyName,
    label: p.propertyName,
    meta: add.meta,
    run: () => {},
    caption: `${p.propertyName} · ${count} ${count === 1 ? 'part' : 'parts'}`,
    items: [
      ...partRows,
      {
        ...add,
        key: `${p.propertyName}#add`,
        label: partKind === 'Point' ? 'Pick new point' : 'Add part',
      },
    ],
  };
  return hovering(multi, p, null, onHover);
}

/** A property's own row: a single shape's one row, a Multi* property's Add row. */
function ownRow(
  p: GeoProperty,
  onDraw: DrawFn,
  editInPlace: boolean,
  onPick: ((prop: GeoProperty) => void) | undefined,
): MenuSubItem {
  const partKind = partKindOf(p.kind);
  return partKind ? addRow(p, partKind, onDraw, onPick) : shapeRow(p, onDraw, editInPlace, onPick);
}

/** The twin menu's Geospatial submenu, one row per property: name, kind and
 *  state, and the verb. An empty LineString / Polygon draws (`onDraw` mode
 *  'new'); a filled one with its `vertices` edits in place (mode 'edit'); a
 *  filled one without them, or on a viewer below protocol 13 (`editInPlace`
 *  false), redraws from nothing. Redrawing an editable property is the
 *  details row's job, not a second menu row. A Point row picks (`onPick`, the
 *  next scene click sets it); a host without `onPick` lists it disabled,
 *  saying where it is edited instead. A Multi* property's row adds a part
 *  ("Add": `onDraw` mode 'new' with the part's kind, the host draws part
 *  `partCount`; a MultiPoint row picks it, "Pick", through `onPick`). Given
 *  its `parts`, the row opens a nested submenu instead (`items`, caption
 *  "geomultiline · 3 parts"): one row per part ("part 2", edited or picked as
 *  the shape menu arms a part: `partCount` set to it, with its vertices),
 *  then that Add row ("Add part", "Pick new point"). With `removes`, a part
 *  row removes its part and a set single-shape or Point row deletes the
 *  value (`MenuSubItem.remove`), and its `onHover` hears the pointer on a
 *  property row (part null) or a part row (that part), never an Add row.
 *  Disabled rows sort last. */
export function geoMenuRows(
  props: readonly GeoProperty[],
  onDraw: DrawFn,
  editInPlace = true,
  onPick?: (prop: GeoProperty) => void,
  removes: GeoMenuRemoves = {},
): MenuSubItem[] {
  const rows = props.map((p) => propertyRow(p, onDraw, editInPlace, onPick, removes));
  // Authorable properties first, the greyed ones last (the mockup's grouping).
  return [...rows.filter((r) => !r.disabled), ...rows.filter((r) => r.disabled)];
}

/** What a right-clicked shape's menu (`GeoPropertyMenu`) can do: the
 *  `geoMenuRows` callbacks, and the rows around them. */
export interface GeoShapeMenuActions {
  /** As in `geoMenuRows`. For a part the property comes with `partCount`
   *  set to that part (the index a Multi* row targets) and the part's
   *  `vertices`, so a host arms it exactly as a submenu row. Omit and the
   *  menu has no authoring rows (a reader). */
  onDraw?: (prop: GeoProperty, kind: PathKind, mode: PathDrawMode) => void;
  onPick?: (prop: GeoProperty) => void;
  editInPlace?: boolean;
  /** "Remove part" on a Multi* part. */
  onRemovePart?: () => void;
  /** "Delete value" on a set single shape or Point. */
  onDeleteValue?: () => void;
  /** "Snap to ground" on the shape: every vertex takes the height under it. */
  onSnapToGround?: () => void;
  /** Why "Snap to ground" cannot run here (the row shows it, disabled). */
  snapToGroundDisabled?: string;
  /** "Properties": the details on that property and part. */
  onProperties?: () => void;
  /** "Drive" on a LineString or a MultiLineString part (`driveVertices`), a
   *  read action: its submenu picks "From start" or "From end" (`reverse`). */
  onDrive?: (prop: GeoProperty, part: number | null, reverse: boolean) => void;
  /** An armed geo edit: its row ends it, and the authoring rows are
   *  disabled meanwhile (one tool at a time). */
  armed?: { label: string; run: () => void } | null;
}

/** "geoline · LineString · 5 vertices", "geomultiline · MultiLineString ·
 *  part 2 · 3 vertices", "pumps · MultiPoint · point 1 · 65.52, 23.10": the
 *  shape menu's property line. */
export function geoShapeLine(prop: GeoProperty, part: number | null): string {
  const partKind = partKindOf(prop.kind);
  // A point's coordinates as `describe` prints them, else whether it is set.
  const point = (v: GeoVertex | undefined, set: boolean) =>
    v ? describe(valueOf('Point', [v]), 'Point').replace('Point · ', '') : set ? 'set' : 'not set';
  let state: string;
  if (partKind && part != null) {
    const v = prop.parts?.[part];
    const n = v?.length;
    const count = n == null ? '' : ` · ${n} ${n === 1 ? 'vertex' : 'vertices'}`;
    state =
      partKind === 'Point'
        ? `${prop.kind} · point ${part + 1} · ${point(v?.[0], true)}`
        : `${prop.kind} · part ${part + 1}${count}`;
  } else if (prop.kind === 'Point') {
    state = `Point · ${point(prop.vertices?.[0], prop.vertexCount != null)}`;
  } else if (partKind) {
    state = prop.partCount == null ? `${prop.kind} · not set` : parts(prop.kind, prop.partCount);
  } else {
    state = describeVertices(prop.kind, prop.vertexCount);
  }
  return `${prop.propertyName} · ${state}`;
}

/** The rows of a right-clicked shape's menu: the property's own
 *  `geoMenuRows` entry for that shape (an Edit of a part edits that part, a
 *  MultiPoint part is a Pick of it), then for a Multi* part "Add part" (the
 *  submenu row) and "Remove part", for a set single shape "Delete value",
 *  then "Snap to ground", "Drive" and "Properties". While an edit is armed
 *  its "Done" row comes first and the authoring rows (Snap to ground
 *  included) are disabled. */
export function geoShapeMenuRows(
  prop: GeoProperty,
  part: number | null,
  a: GeoShapeMenuActions,
): MenuSubItem[] {
  const rows: MenuSubItem[] = [];
  const { onDraw, onPick } = a;
  const editInPlace = a.editInPlace ?? true;
  const busy = a.armed ? 'Finish the edit first' : undefined;
  const row = (key: string, label: string, r: MenuSubItem): MenuSubItem => ({
    key,
    label,
    verb: r.verb,
    meta: busy ?? (r.disabled ? r.meta : undefined),
    disabled: !!busy || r.disabled,
    run: r.run,
  });
  if (onDraw) {
    const partKind = partKindOf(prop.kind);
    if (partKind && part != null) {
      const n = part + 1;
      const noun = partKind === 'Point' ? 'point' : 'part';
      // The part as the single shape it is, armed as the part; a missing vertex list redraws it.
      const { shape: single, target } = partOf(prop, partKind, part);
      const shape = shapeRow(
        single,
        (_p, kind, mode) => onDraw(target, kind, mode),
        editInPlace,
        onPick && (() => onPick(target)),
      );
      rows.push(row('shape', `${shape.verb} ${noun} ${n}`, shape));
      // The submenu's Add row of the property.
      const add = ownRow(prop, onDraw, editInPlace, onPick);
      rows.push(row('add', partKind === 'Point' ? 'Pick new point' : 'Add part', add));
      if (a.onRemovePart) {
        rows.push(
          row('remove', `Remove ${noun} ${n}`, { key: '', label: '', run: a.onRemovePart }),
        );
      }
    } else {
      const shape = ownRow(prop, onDraw, editInPlace, onPick);
      rows.push(row('shape', shape.verb ?? 'Edit', shape));
      if (a.onDeleteValue && !partKind && prop.vertexCount != null) {
        rows.push(row('delete', 'Delete value', { key: '', label: '', run: a.onDeleteValue }));
      }
    }
  }
  if (a.onSnapToGround) {
    const why = a.snapToGroundDisabled;
    rows.push(
      row('snap', 'Snap to ground', {
        key: '',
        label: '',
        meta: why,
        disabled: !!why,
        run: a.onSnapToGround,
      }),
    );
  }
  const { onDrive } = a;
  if (
    onDrive &&
    (prop.kind === 'LineString' || (prop.kind === 'MultiLineString' && part != null))
  ) {
    const vs = driveVertices(prop, part);
    const end = (key: string, label: string, reverse: boolean): MenuSubItem => ({
      key,
      label,
      run: () => onDrive(prop, part, reverse),
    });
    const drive = row('drive', 'Drive', {
      key: 'drive',
      label: 'Drive',
      meta: vs ? undefined : 'No elevation on this line',
      disabled: !vs,
      run: () => {},
    });
    // One row, the direction in its submenu (a disabled row opens nothing).
    if (!drive.disabled) {
      drive.items = [end('drive-start', 'From start', false), end('drive-end', 'From end', true)];
    }
    rows.push(drive);
  }
  if (a.armed) rows.unshift({ key: 'done', label: a.armed.label, run: a.armed.run });
  if (a.onProperties) rows.push({ key: 'properties', label: 'Properties', run: a.onProperties });
  return rows;
}

/** The vertices a drive follows (`lineOfSightPath`): part `part`'s when it is
 *  set, else the property's, closed back to the start for a closed line. Null
 *  when there is no list, fewer than 2 vertices, or a vertex without `elev`. */
export function driveVertices(prop: GeoProperty, part: number | null): GeoVertex[] | null {
  const open = part != null ? prop.parts?.[part] : prop.vertices;
  if (!open || open.length < 2 || open.some((v) => v.elev == null)) return null;
  return closePath(open, part != null ? !!prop.closedParts?.[part] : prop.closed);
}

/** A right-clicked shape (`geoContextMenu`, a map shape) as its menu takes
 *  it: the property among the twin's `props`, and the part for a Multi* one
 *  (null for a single shape, whatever part the scene reported). Null when
 *  the twin's model has no such property. */
export function geoShapeOf(
  props: readonly GeoProperty[],
  propertyName: string,
  part?: number | null,
): { property: GeoProperty; part: number | null } | null {
  const property = props.find((p) => p.propertyName === propertyName);
  if (!property) return null;
  return { property, part: partKindOf(property.kind) ? (part ?? null) : null };
}
