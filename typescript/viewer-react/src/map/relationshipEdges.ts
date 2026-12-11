/** The pure part of a map's relationship lines: which relationship rows it draws, where their ends go, and how they look. */
import { relationshipColor, relationshipHue } from './modelColors';

export interface RelationshipEdge {
  /** The row's relationshipId: a line click reports it together with the source twin. */
  id: bigint;
  source: string;
  target: string;
  name: string;
  /** Relative to the shown twin, as the 3D viewer colours it. None for a row shown only by its type
   *  (the type filter): its line takes the relationship's own colour. */
  direction?: 'outgoing' | 'incoming';
}

const NONE: ReadonlySet<string> = new Set();

/** Rows touching a shown twin, both directions (same rule as the 3D viewer), plus every
 *  row whose relationship name is in `shownTypes` (the type filter), with no direction. A row's
 *  relationship name is its `name` column. */
export function relationshipEdges(
  rows: Iterable<{
    relationshipId: bigint;
    sourceTwinId: string;
    targetTwinId: string;
    name: string;
  }>,
  shownTwinIds: ReadonlySet<string>,
  shownTypes: ReadonlySet<string> = NONE,
): RelationshipEdge[] {
  const out: RelationshipEdge[] = [];
  for (const { relationshipId: id, sourceTwinId: source, targetTwinId: target, name } of rows) {
    if (shownTwinIds.has(source)) out.push({ id, source, target, name, direction: 'outgoing' });
    else if (shownTwinIds.has(target))
      out.push({ id, source, target, name, direction: 'incoming' });
    else if (shownTypes.has(name)) out.push({ id, source, target, name });
  }
  return out;
}

/** How a relationship line looks on a 2D map: its colour, and the colour of a casing drawn under it (null: none). */
export interface RelationshipLineStyle {
  color: string;
  casing: string | null;
}

// A line in its relationship's own colour over the light map tiles (Street, Terrain): the pale
// band almost disappears there, so it is darker and more saturated, and a thin white casing under
// it keeps it apart from the dark parts of a tile (Terrain draws buildings dark grey).
const LIGHT_MAP_SATURATION = 50;
const LIGHT_MAP_LIGHTNESS = 30;
const LIGHT_MAP_CASING = '#ffffff';

/**
 * How a relationship line looks on a 2D map over a base layer (`dark`: the layer's `dark` in
 * `TILE_LAYERS`). A line with a direction is orange out and teal in, over any base layer. A line
 * without one takes its relationship's own colour (the hue of `relationshipHue`): the pale
 * `relationshipColor` over dark imagery (Satellite), and over the light map tiles (Street, Terrain)
 * a darker shade of that hue on a thin white casing.
 */
export function relationshipLineStyle(
  edge: Pick<RelationshipEdge, 'name' | 'direction'>,
  dark: boolean,
): RelationshipLineStyle {
  if (edge.direction || dark)
    return { color: relationshipColor(edge.name, edge.direction), casing: null };
  return {
    color: `hsl(${relationshipHue(edge.name)}, ${LIGHT_MAP_SATURATION}%, ${LIGHT_MAP_LIGHTNESS}%)`,
    casing: LIGHT_MAP_CASING,
  };
}

export interface LatLngLike {
  lat: number;
  lng: number;
}

/** Map event a host editor fires with the live position of the twin it edits (`at`, null when it
 *  closes): that twin is out of the cluster group while edited, so no marker answers for it. */
export const LIVE_END_EVENT = 'tt:twin-live-position';
export interface LiveEnd {
  twinId: string;
  at: LatLngLike;
}

/** Where a line end goes: the twin being edited at its live position, else `placed` (its marker,
 *  cluster bubble or geo centre). Null when that is not a finite point: the edge is skipped,
 *  never drawn through NaN (Leaflet throws "Invalid LatLng object"). */
export function lineEnd(
  twinId: string,
  live: LiveEnd | null,
  placed: (twinId: string) => LatLngLike | null | undefined,
): LatLngLike | null {
  const p = live?.twinId === twinId ? live.at : placed(twinId);
  return p && Number.isFinite(p.lat) && Number.isFinite(p.lng) ? p : null;
}

export interface EdgeBundle {
  a: LatLngLike;
  b: LatLngLike;
  /** The first edge of the bundle (its name and direction, or none, are the bundle's). */
  edge: RelationshipEdge;
  /** Every edge drawn as this line, `edge` first. */
  edges: RelationshipEdge[];
}

/** The lines to draw: edges with both ends placed (`lineEnd`) and apart, those
 *  whose ends collapse onto the same bubble pair (same name and direction, or none) once. */
export function bundleEdges(
  edges: readonly RelationshipEdge[],
  live: LiveEnd | null,
  placed: (twinId: string) => LatLngLike | null | undefined,
): EdgeBundle[] {
  const bundles = new Map<string, EdgeBundle>();
  for (const edge of edges) {
    const a = lineEnd(edge.source, live, placed);
    const b = lineEnd(edge.target, live, placed);
    if (!a || !b || (a.lat === b.lat && a.lng === b.lng)) continue;
    const key = `${a.lat},${a.lng}|${b.lat},${b.lng}|${edge.name}|${edge.direction ?? ''}`;
    const bundle = bundles.get(key);
    if (bundle) bundle.edges.push(edge);
    else bundles.set(key, { a, b, edge, edges: [edge] });
  }
  return [...bundles.values()];
}

/**
 * Each bundle's lane among the bundles that join the same two points, either way round, so
 * two relationships between one pair of twins (A→B outgoing and B→A incoming, or two names)
 * lie side by side instead of on top of each other. 0 for a bundle alone on its pair, else a
 * centred step: -0.5 and 0.5 for two, -1, 0 and 1 for three. The sign is relative to the
 * bundle's own `a`→`b` direction (a reversed bundle's is negated), so a renderer offsets every
 * line to the left of its own direction by `lane` × its gap and the lanes never cross. The order
 * within a pair is by name, then direction, so a redraw never swaps two lines.
 */
export function bundleLanes(bundles: readonly EdgeBundle[]): number[] {
  const pairs = new Map<string, { i: number; forward: boolean; order: string }[]>();
  bundles.forEach((bundle, i) => {
    const p = `${bundle.a.lat},${bundle.a.lng}`;
    const q = `${bundle.b.lat},${bundle.b.lng}`;
    const forward = p < q;
    const key = forward ? `${p}|${q}` : `${q}|${p}`;
    const order = `${bundle.edge.name}\u0000${bundle.edge.direction ?? ''}\u0000${forward ? 0 : 1}`;
    const list = pairs.get(key);
    if (list) list.push({ i, forward, order });
    else pairs.set(key, [{ i, forward, order }]);
  });
  const lanes: number[] = Array.from({ length: bundles.length }, () => 0);
  for (const list of pairs.values()) {
    if (list.length < 2) continue;
    list.sort((x, y) => (x.order < y.order ? -1 : x.order > y.order ? 1 : 0));
    list.forEach(({ i, forward }, k) => {
      const lane = k - (list.length - 1) / 2;
      lanes[i] = forward ? lane : -lane;
    });
  }
  return lanes;
}
