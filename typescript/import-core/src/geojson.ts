/**
 * GeoJSON source adapter: projects a FeatureCollection into ONE virtual sheet
 * (one row per feature) so GeoJSON rides the same mapping canvas / Turbot
 * proposal / validate / apply path as CSV/XLSX/IFC — mirrors `ifc.ts`'s shape
 * (an exported analyze function producing `ParsedSheet`s the one mapping
 * engine consumes).
 *
 * Import format matrix: "GeoJSON | tabular + geo |
 * features → rows; geometry → IR geo/location metadata (already in
 * `TwinGraphData.metadata`)". The geo pathway already exists end to end:
 * `EntityMapping.geo = { latFrom, lonFrom, elevationFrom }` (spec.ts) names
 * ordinary columns, and `transformSource` (transform.ts) reads those columns
 * into `$turboTwin.location` on the twin JSON. This adapter therefore just
 * has to SYNTHESIZE plain `longitude`/`latitude`/`elevation` columns from
 * each feature's geometry — no new mapping/transform code is needed. Naming
 * them exactly `longitude`/`latitude` is also what makes `profile.ts`'s
 * `inferType` tag them `latlon` for free (see its `LAT_NAME`/`LON_NAME`).
 *
 * ── v1 simplifications (documented, not bugs) ───────────────────────────────
 * 1. **Geometry → lon/lat is exact for `Point` only.** For `LineString` /
 *    `Polygon` / `MultiPoint` / `MultiLineString` / `MultiPolygon` we emit the
 *    geometry's CENTROID into the same `longitude`/`latitude` columns, plus a
 *    `geometryType` column carrying the original GeoJSON type so the human/AI
 *    mapper can tell a point from an approximated shape. The "centroid" is a
 *    naive arithmetic mean of every vertex in the geometry (all rings for
 *    Polygon/MultiPolygon, including holes) — NOT an area- or length-weighted
 *    centroid. That's adequate for placing a marker near the feature, not for
 *    precise centroid math. `elevation` is only ever populated for `Point`
 *    geometries carrying a 3rd coordinate — never derived for the centroid
 *    case.
 * 2. **`GeometryCollection` and missing/null geometry are not centroided** —
 *    `longitude`/`latitude`/`elevation` are left empty; `geometryType` still
 *    carries the raw `type` string when one exists.
 * 3. **Nested-object (or array) property values are JSON-stringified into the
 *    cell**, not dot-path flattened like the generic JSON adapter
 *    (`adapters.ts`'s `flattenRow`) — guards against a pathological deeply
 *    nested `properties` object exploding into hundreds of synthetic columns.
 * 4. **A bare `Feature` root is wrapped as a 1-feature collection.** A bare
 *    geometry root (e.g. `{"type":"Point","coordinates":[...]}`) is rejected
 *    with a clear error — there's no `properties`/twin-identity to hang a row
 *    on, so silently accepting it would produce a meaningless single-cell sheet.
 *
 * Ghost markers (rendering these positions in the 3D viewer pre-import) are
 * explicitly OUT OF SCOPE here — separate P3 item per the plan.
 */
import type { ParsedSheet, ParsedSource } from './adapters';

const GEOMETRY_TYPES_WITH_CENTROID = new Set([
  'Point',
  'MultiPoint',
  'LineString',
  'MultiLineString',
  'Polygon',
  'MultiPolygon',
]);

const BARE_GEOMETRY_TYPES = new Set([...GEOMETRY_TYPES_WITH_CENTROID, 'GeometryCollection']);

interface GeoJsonFeature {
  type?: unknown;
  id?: unknown;
  properties?: unknown;
  geometry?: unknown;
}

/** Does this already-parsed JSON value sniff as a GeoJSON Feature/FeatureCollection root? */
export function looksLikeGeoJsonRoot(value: unknown): boolean {
  if (!value || typeof value !== 'object' || Array.isArray(value)) return false;
  const type = (value as { type?: unknown }).type;
  return type === 'FeatureCollection' || type === 'Feature';
}

function normalizeToFeatures(root: unknown): GeoJsonFeature[] {
  if (!root || typeof root !== 'object' || Array.isArray(root)) {
    throw new Error(
      "Not a GeoJSON document — expected an object with a 'type' of 'FeatureCollection' or 'Feature' at the root.",
    );
  }
  const type = (root as { type?: unknown }).type;
  if (type === 'FeatureCollection') {
    const features = (root as { features?: unknown }).features;
    if (!Array.isArray(features)) {
      throw new Error("GeoJSON FeatureCollection is missing its 'features' array.");
    }
    return features.map((f, i) => {
      if (!f || typeof f !== 'object' || Array.isArray(f)) {
        throw new Error(`GeoJSON feature at index ${i} is not an object.`);
      }
      return f as GeoJsonFeature;
    });
  }
  if (type === 'Feature') {
    return [root as GeoJsonFeature];
  }
  if (typeof type === 'string' && BARE_GEOMETRY_TYPES.has(type)) {
    throw new Error(
      `A bare GeoJSON geometry ('${type}') at the document root is not supported — it carries no ` +
        `properties to become row data. Wrap it in a Feature, e.g. ` +
        `{"type":"Feature","geometry": <this>, "properties": {}}.`,
    );
  }
  throw new Error("Not a GeoJSON document — expected a 'type' of 'FeatureCollection' or 'Feature' at the root.");
}

/** Recursively collect leaf [lon, lat, elev?] positions from a coordinates array of any nesting depth. */
function collectPositions(node: unknown, out: number[][]): void {
  if (!Array.isArray(node) || node.length === 0) return;
  if (typeof node[0] === 'number') {
    out.push(node as number[]);
    return;
  }
  for (const child of node) collectPositions(child, out);
}

function average(nums: number[]): number {
  return nums.reduce((a, b) => a + b, 0) / nums.length;
}

interface Centroid {
  longitude: number;
  latitude: number;
  /** Only ever set for a true `Point` geometry with a 3rd coordinate. */
  elevation?: number;
}

/**
 * Point → its own coordinate (averaging a single position is a no-op, so this
 * naturally also covers the "exact for Point" requirement). Other supported
 * types → naive vertex-average "centroid" (see file header, simplification 1).
 */
function centroidOf(geometry: unknown): Centroid | null {
  if (!geometry || typeof geometry !== 'object' || Array.isArray(geometry)) return null;
  const g = geometry as { type?: unknown; coordinates?: unknown };
  if (typeof g.type !== 'string' || !GEOMETRY_TYPES_WITH_CENTROID.has(g.type)) return null;
  const positions: number[][] = [];
  collectPositions(g.coordinates, positions);
  if (positions.length === 0) return null;
  const longitude = average(positions.map((p) => p[0]));
  const latitude = average(positions.map((p) => p[1]));
  if (!Number.isFinite(longitude) || !Number.isFinite(latitude)) return null;
  const centroid: Centroid = { longitude, latitude };
  if (g.type === 'Point' && positions[0].length >= 3 && Number.isFinite(positions[0][2])) {
    centroid.elevation = positions[0][2];
  }
  return centroid;
}

function geometryTypeOf(geometry: unknown): string | null {
  if (!geometry || typeof geometry !== 'object' || Array.isArray(geometry)) return null;
  const type = (geometry as { type?: unknown }).type;
  return typeof type === 'string' ? type : null;
}

/** Pathological-input guard: nested objects/arrays JSON-stringify into the cell rather than exploding columns. */
function cellValue(v: unknown): unknown {
  if (v === null || v === undefined) return null;
  if (typeof v === 'object') return JSON.stringify(v);
  return v;
}

function baseName(fileName: string): string {
  const stem = fileName.replace(/\.[^.]+$/, '');
  return stem || 'features';
}

/** Column-union of every feature's `properties` keys, first-seen order. */
function propertyColumns(features: GeoJsonFeature[]): string[] {
  const cols = new Set<string>();
  for (const f of features) {
    const props = f.properties;
    if (props && typeof props === 'object' && !Array.isArray(props)) {
      for (const k of Object.keys(props as Record<string, unknown>)) cols.add(k);
    }
  }
  return [...cols];
}

/** Build the sheet from an already-`JSON.parse`d value (shared by `.geojson` and sniffed `.json`). */
/**
 * First candidate name not already taken; falls back to numeric suffixes on
 * the last candidate if all collide. Source `properties` keys always keep
 * their original names — it's the SYNTHESIZED columns that get renamed, since
 * silently clobbering a property named `longitude`/`latitude` (very common in
 * geo exports) with the derived value would be data loss. Fallbacks are
 * chosen so `profile.ts`'s anchored `LAT_NAME`/`LON_NAME` regexes still tag
 * the first fallback (`lat`/`lon`) as `latlon`.
 */
function pickColumn(candidates: string[], taken: Set<string>): string {
  for (const c of candidates) {
    if (!taken.has(c)) return c;
  }
  const base = candidates[candidates.length - 1];
  let i = 2;
  while (taken.has(`${base}${i}`)) i += 1;
  return `${base}${i}`;
}

export function geoJsonSourceFromValue(value: unknown, name: string): ParsedSource {
  const features = normalizeToFeatures(value);

  const anyId = features.some((f) => f.id !== undefined && f.id !== null);
  const propCols = propertyColumns(features);
  const taken = new Set<string>(propCols);
  // Feature.id is a first-class id-candidate column (useful as a twin-id
  // source) — avoid colliding with a `properties.id` that some sources carry.
  const idColumn = pickColumn(['id', 'featureId'], taken);
  taken.add(idColumn);
  // Synthesized geometry columns, collision-safe against property keys.
  const lonCol = pickColumn(['longitude', 'lon', 'geometryLongitude'], taken);
  taken.add(lonCol);
  const latCol = pickColumn(['latitude', 'lat', 'geometryLatitude'], taken);
  taken.add(latCol);
  const elevCol = pickColumn(['elevation', 'geometryElevation'], taken);
  taken.add(elevCol);
  const geomTypeCol = pickColumn(['geometryType', 'geoJsonGeometryType'], taken);

  const columns = [...(anyId ? [idColumn] : []), ...propCols, lonCol, latCol, elevCol, geomTypeCol];

  const rows: Record<string, unknown>[] = features.map((f) => {
    const row: Record<string, unknown> = {};
    if (anyId) row[idColumn] = f.id ?? null;
    const props =
      f.properties && typeof f.properties === 'object' && !Array.isArray(f.properties)
        ? (f.properties as Record<string, unknown>)
        : {};
    for (const col of propCols) {
      row[col] = col in props ? cellValue(props[col]) : null;
    }
    const centroid = centroidOf(f.geometry);
    row[lonCol] = centroid?.longitude ?? null;
    row[latCol] = centroid?.latitude ?? null;
    row[elevCol] = centroid?.elevation ?? null;
    row[geomTypeCol] = geometryTypeOf(f.geometry);
    return row;
  });

  const sheet: ParsedSheet = { name: baseName(name), columns, rows };
  return { kind: 'geojson', name, sheets: [sheet] };
}

export function parseGeoJson(name: string, text: string): ParsedSource {
  let value: unknown;
  try {
    value = JSON.parse(text);
  } catch (e) {
    throw new Error(`GeoJSON parse error: ${e instanceof Error ? e.message : String(e)}`);
  }
  return geoJsonSourceFromValue(value, name);
}
