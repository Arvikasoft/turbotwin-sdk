/**
 * Spatial twin queries — `find_twins_in` and `whats_in_my_view`
 * (box, radius and frustum).
 *
 * Shape of the work: every shape reduces to a lat/lon PREFILTER
 * BOX plus a per-row test. A box is its own prefilter; a radius uses the
 * bounding box of the circle (longitude widened by 1/cos(lat) so the box can
 * never clip the circle) followed by a haversine test; a frustum uses the
 * circle of radius `farM` around the camera followed by a camera-space test
 * (`frustumOffAxisDeg`). `whats_in_my_view` is the frustum shape bound to the
 * asker's own camera, as a named tool because a planner reaches for a name
 * far more reliably than for a nested shape argument.
 *
 * `find_path` (the pure `findPath` plus its handler) is the line-network
 * half: the shortest path along twins that store a Geospatial LineString.
 *
 * Data sources:
 *   - camera poses (frustum only): mp `my_session_camera_poses`, the
 *     membership-scoped view over `avatar_state` rows that carry a geo pose.
 *     The asker is matched by identity hex against `presence_state`, the same
 *     way `get_player_context` tags the asker; several connected presences
 *     (web + Unreal) resolve to the freshest pose.
 *   - static twins: core `twin_position` (non-optional, indexed).
 *     The table is NOT static-only: a Dynamic twin has a row too, holding the
 *     seed pose it renders at until its stream reports, so those rows are
 *     matched against `turbotwin_metadata` and only used as a labelled
 *     fallback (`source: "seed"`) when telemetry has no live pose.
 *     Read from the db the caller hands in, like every other handler in this
 *     directory: a subscribed cache, or a one-off snapshot of the rows
 *     (`readSpatialCore` in one-off-reads.ts), so no HTTP round trip and no
 *     scoped token.
 *   - dynamic twins: telemetry `twin_transform` (one row per stream, latest
 *     pose), matched to core `turbotwin_metadata` rows whose `location_mode`
 *     is Dynamic by `stream_name`.
 *   - `asOf`: the cache cannot answer the past, so that branch alone goes
 *     through `executeTemporalSql` with a real server-side WHERE, which is
 *     exactly what that table bought (the old `Option<f64>` columns could not be
 *     compared in SQL at all).
 *
 * Known ceiling, stated in the tool description: a match is by twin ORIGIN
 * POINT, not mesh extents. The antimeridian and the poles are not handled: a
 * search box is not split at +-180 degrees.
 */
import { z } from 'zod';
import { serializeForTool } from '../types.js';
import { buildTwinDisplayNameMap } from '../twin-names.js';
import { executeTemporalSql, validateTimestamp } from '../temporal.js';
import type { SdkConfig } from '../connection.js';
import { findTwinPropertyValues, type TwinCoreConnectionLike } from './twin.js';
import { haversineMeters, R_EARTH_M } from '../geo/haversine.js';

// ─────────────────────────────────────────────────────────────────────────────
// Structural row + connection interfaces (permissive, same style as twin.ts)
// ─────────────────────────────────────────────────────────────────────────────

interface TwinPositionRow {
  twinId: string;
  latitude: number;
  longitude: number;
  elevation: number;
}

interface MetadataRowLike {
  twinId: string;
  locationMode?: { tag?: string } | string | null;
  streamName?: string | null;
}

interface TransformRowLike {
  streamName: string;
  latitude: number;
  longitude: number;
  elevation: number;
}

/** Core-module connection shape used by the spatial tool. Every table is
 *  optional: deploy skew (a core published before `twin_position`) degrades to an
 *  honest message instead of throwing, and the display-name tables are the
 *  same optional set `buildTwinDisplayNameMap` already tolerates. */
export interface SpatialCoreConnectionLike {
  db: {
    /** Absent on a core module published before 2026-09. */
    twin_position?: { iter(): Iterable<TwinPositionRow> };
    digital_twin?: { iter(): Iterable<{ twinId: string; dtmi: string }> };
    /** Needed only to resolve which streams belong to Dynamic twins. */
    turbotwin_metadata?: { iter(): Iterable<MetadataRowLike> };
    system_config?: { iter(): Iterable<{ configKey: string; configValue: string }> };
    twin_property?: { iter(): Iterable<{ twinId: string; name: string; propertyId: { toString(): string } | bigint | string }> };
    primitive_property_string?: { iter(): Iterable<{ propertyId: { toString(): string } | bigint | string; value: string }> };
    /** `find_path`'s network: rows whose value is a Geospatial LineString. */
    complex_property?: { iter(): Iterable<ComplexPropertyRowLike> };
  };
}

/** `complex_property` row as the client cache holds it: `value` is the
 *  `ComplexValue` tagged union, a line is `Geospatial` > `LineString`. */
interface ComplexPropertyRowLike {
  twinId: string;
  name: string;
  value?: {
    tag?: string;
    value?: {
      tag?: string;
      value?: { coordinates?: { longitude: number; latitude: number; altitude?: number | null }[] };
    };
  } | null;
}

/** Telemetry-module connection shape: live dynamic poses. */
export interface SpatialTelemetryConnectionLike {
  db: {
    twin_transform?: { iter(): Iterable<TransformRowLike> };
  };
}

/** `my_session_camera_poses` row (an `avatar_state` row with a geo pose). */
interface CameraPoseRowLike {
  presenceId: { toString(): string } | bigint;
  geoLat?: number | null;
  geoLon?: number | null;
  geoElev?: number | null;
  headingDeg?: number | null;
  pitchDeg?: number | null;
  vfovDeg?: number | null;
  aspect?: number | null;
  lastUpdate?: { microsSinceUnixEpoch?: bigint } | null;
}

interface PresenceRowLike {
  presenceId: { toString(): string } | bigint;
  userIdentity?: { toHexString(): string } | null;
  isConnected?: boolean;
}

/** Multiplayer-module connection shape: who is asking, and where their
 *  camera is. Both tables optional for the same deploy-skew reason as core. */
export interface SpatialMultiplayerConnectionLike {
  identity?: { toHexString(): string } | null;
  db: {
    presence_state?: { iter(): Iterable<PresenceRowLike> };
    /** Absent on an mp module published before 2026-09. */
    my_session_camera_poses?: { iter(): Iterable<CameraPoseRowLike> };
  };
}

/** What the handler reads. `temporal` is needed only for `asOf`;
 *  `multiplayer` (+ `askerHex`) only for the frustum shape. */
export interface SpatialSources {
  core?: SpatialCoreConnectionLike | null;
  telemetry?: SpatialTelemetryConnectionLike | null;
  /** SQL-over-HTTP lane for the `asOf` branch: the caller's SdkConfig plus
   *  the literal core database name (`{org}-{project}-core`). */
  temporal?: { config: SdkConfig; coreModule: string } | null;
  multiplayer?: SpatialMultiplayerConnectionLike | null;
  /** Identity hex of whoever is asking, when it is not the connection's own
   *  (the agent SDK: the ambient chat sender). With or without `0x`. Falls
   *  back to `multiplayer.identity` (the MCP server: the user's own token). */
  askerHex?: string | null;
}

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

function errStr(e: unknown): string {
  return e instanceof Error ? e.message : String(e);
}

function safeJson(value: unknown): string {
  return JSON.stringify(serializeForTool(value));
}

const DEG = Math.PI / 180;

/** Initial compass bearing, degrees, 0 = north, clockwise. */
function bearingDegrees(lat1: number, lon1: number, lat2: number, lon2: number): number {
  const p1 = lat1 * DEG;
  const p2 = lat2 * DEG;
  const dl = (lon2 - lon1) * DEG;
  const y = Math.sin(dl) * Math.cos(p2);
  const x = Math.cos(p1) * Math.sin(p2) - Math.sin(p1) * Math.cos(p2) * Math.cos(dl);
  return (Math.atan2(y, x) / DEG + 360) % 360;
}

interface Box {
  south: number;
  west: number;
  north: number;
  east: number;
}

/**
 * Bounding box of a circle. Longitude degrees are widened by 1/cos(lat)
 * taken at the WORST (highest-|lat|) edge of the box, so the box is a strict
 * superset of the circle and the haversine test is the only thing that can
 * reject a row.
 */
export function circleBoundingBox(lat: number, lon: number, meters: number): Box {
  const dLat = meters / R_EARTH_M / DEG;
  const worstLat = Math.min(89.9, Math.abs(lat) + dLat);
  // cos is clamped so a centre next to a pole yields a finite box rather than
  // Infinity; the poles are out of scope.
  const dLon = dLat / Math.max(Math.cos(worstLat * DEG), 1e-6);
  return {
    south: lat - dLat,
    north: lat + dLat,
    west: lon - dLon,
    east: lon + dLon,
  };
}

function inBox(b: Box, lat: number, lon: number): boolean {
  return lat >= b.south && lat <= b.north && lon >= b.west && lon <= b.east;
}

// The viewer's `CameraPose` in protocol.rs.
/** A camera to test twins against. Angles in degrees: `headingDeg` is a
 *  compass bearing (0 = north, clockwise), `pitchDeg` is negative looking
 *  down, both as the 3D viewer reports them. */
export interface CameraView {
  lat: number;
  lon: number;
  /** Metres in the project height datum, like `avatar_state.geo_elev`. */
  elev: number;
  headingDeg: number;
  pitchDeg: number;
  vfovDeg: number;
  aspect: number;
  farM: number;
}

/** The 3D viewer's default perspective camera; used when a pre-level-15 viewer (or a
 *  non-perspective camera) reported no field of view. */
export const DEFAULT_VFOV_DEG = 45;
export const DEFAULT_ASPECT = 16 / 9;
export const DEFAULT_FAR_M = 2000;
/** With no explicit farM, the view reaches this many camera heights. The viewer
 *  opens kilometres up, so a fixed far stops short of the ground and reports an
 *  empty view with the site on screen. The camera's elevation stands in for its
 *  height above ground, which the pose does not carry, so at a high-altitude site
 *  the view reaches further than it needs; the field-of-view test still applies. */
const FAR_PER_CAMERA_ELEV = 4;
/** A pose older than this gets a warning: asking from an open viewer publishes
 *  one first, so an old pose means the viewer was closed or the publish failed. */
const STALE_POSE_S = 300;
/** Per-twin slack in metres, the same for every twin: the test does not read a
 *  twin's mesh bounds, so a large twin can be on screen while its origin is not. */
const PAD_M = 5;

/**
 * Angle between the camera's view axis and the twin, in degrees, or `null`
 * when the twin is outside the frustum. Equirectangular ENU around the
 * camera (exact enough below 100 km), yaw by heading, pitch about the right
 * axis, then the `|x| <= z*tan(hfov/2)+pad`, `|y| <= z*tan(vfov/2)+pad`,
 * `0 < z <= farM` tests.
 *
 * A twin whose elevation is exactly 0 is treated as having no elevation (a
 * twin without one is stored at 0) and is tested against the horizontal
 * wedge only, at its ground distance. Sea-level sites lose the vertical test,
 * nothing else.
 */
export function frustumOffAxisDeg(cam: CameraView, lat: number, lon: number, elev: number): number | null {
  const e = (lon - cam.lon) * DEG * R_EARTH_M * Math.cos(cam.lat * DEG);
  const n = (lat - cam.lat) * DEG * R_EARTH_M;
  const h = cam.headingDeg * DEG;
  const forward = n * Math.cos(h) + e * Math.sin(h);
  const right = e * Math.cos(h) - n * Math.sin(h);
  const hfov = 2 * Math.atan(Math.tan((cam.vfovDeg * DEG) / 2) * cam.aspect);

  let depth = forward;
  let up = 0;
  const elevationKnown = elev !== 0;
  if (elevationKnown) {
    const u = elev - cam.elev;
    const p = cam.pitchDeg * DEG;
    depth = forward * Math.cos(p) + u * Math.sin(p);
    up = u * Math.cos(p) - forward * Math.sin(p);
  }
  if (depth <= 0 || depth > cam.farM + PAD_M) return null;
  if (Math.abs(right) > depth * Math.tan(hfov / 2) + PAD_M) return null;
  if (elevationKnown && Math.abs(up) > depth * Math.tan((cam.vfovDeg * DEG) / 2) + PAD_M) return null;
  return Math.atan2(Math.hypot(right, up), depth) / DEG;
}

function normHex(hex: string | null | undefined): string {
  return (hex ?? '').replace(/^0x/i, '').toLowerCase();
}

function idStr(id: { toString(): string } | bigint): string {
  return id.toString();
}

interface ResolvedCamera extends CameraView {
  presenceId: string;
  /** `asker` = resolved from the caller's identity, `presence` = named. */
  source: 'asker' | 'presence';
  fovAssumed: boolean;
  /** Seconds since the pose was written; `null` when the row has no timestamp. */
  poseAgeSeconds: number | null;
}

/** "45 minutes", "3 hours", "21 days". */
function ageInWords(seconds: number): string {
  const minutes = Math.round(seconds / 60);
  if (minutes < 120) return `${minutes} minutes`;
  const hours = Math.round(seconds / 3600);
  return hours < 48 ? `${hours} hours` : `${Math.round(seconds / 86400)} days`;
}

/**
 * The camera to look through: a named presence's, or the asker's freshest
 * connected one. `farM` null = the default for this camera's height. Returns a
 * user-facing sentence on failure; the wording matters because it is what the
 * model reads next.
 */
function resolveCamera(
  conn: SpatialSources,
  presenceId: string | null | undefined,
  farM: number | null,
): ResolvedCamera | string {
  const mp = conn.multiplayer;
  const view = mp?.db.my_session_camera_poses;
  if (!view) {
    return 'Camera poses are unavailable: no multiplayer connection, or a multiplayer module published before the camera pose view (my_session_camera_poses). Give a box or radius instead.';
  }
  const usable = Array.from(view.iter()).filter((r) => finite(r.geoLat) && finite(r.geoLon) && finite(r.headingDeg));

  let row: CameraPoseRowLike | undefined;
  let source: ResolvedCamera['source'];
  if (presenceId) {
    source = 'presence';
    row = usable.find((r) => idStr(r.presenceId) === presenceId);
    if (!row) {
      return `No camera pose for presence ${presenceId}: it has not published one (the 3D viewer publishes its camera pose when its user sends a chat message while the viewer is open), or it is not in a session with you.`;
    }
  } else {
    source = 'asker';
    const hex = normHex(conn.askerHex ?? mp.identity?.toHexString?.());
    if (!hex) return 'Cannot tell whose camera to look through: give frustum.presenceId.';
    const presences = mp.db.presence_state;
    if (!presences) return 'Cannot resolve your camera: presence_state is not readable here. Give frustum.presenceId.';
    const mine = new Set<string>();
    for (const p of presences.iter()) {
      if (p.isConnected && normHex(p.userIdentity?.toHexString?.()) === hex) mine.add(idStr(p.presenceId));
    }
    if (mine.size === 0)
      return 'You have no connected presence, so there is no camera to look through. Open the project in the webclient or Unreal and try again.';
    // Web and Unreal share one user; the freshest pose is the one they are
    // looking through now.
    const micros = (r: CameraPoseRowLike) => r.lastUpdate?.microsSinceUnixEpoch ?? 0n;
    for (const r of usable) {
      if (!mine.has(idStr(r.presenceId))) continue;
      if (!row || micros(r) > micros(row)) row = r;
    }
    if (!row) {
      return "No camera pose for you yet. The 3D viewer publishes its camera pose each time you send a message while it is open: open the project's viewer3d page and ask again from there.";
    }
  }

  const fovAssumed = !finite(row.vfovDeg) || !finite(row.aspect);
  const elev = finite(row.geoElev) ? row.geoElev : 0;
  const micros = row.lastUpdate?.microsSinceUnixEpoch;
  return {
    presenceId: idStr(row.presenceId),
    source,
    fovAssumed,
    poseAgeSeconds: micros == null ? null : Math.max(0, Math.round((Date.now() - Number(micros) / 1000) / 1000)),
    lat: row.geoLat as number,
    lon: row.geoLon as number,
    elev,
    headingDeg: row.headingDeg as number,
    pitchDeg: finite(row.pitchDeg) ? row.pitchDeg : 0,
    vfovDeg: finite(row.vfovDeg) ? row.vfovDeg : DEFAULT_VFOV_DEG,
    aspect: finite(row.aspect) ? row.aspect : DEFAULT_ASPECT,
    farM: farM ?? Math.max(DEFAULT_FAR_M, FAR_PER_CAMERA_ELEV * elev),
  };
}

function finite(n: unknown): n is number {
  return typeof n === 'number' && Number.isFinite(n);
}

/** SQL literal for a float column. Always carries a decimal point so the
 *  statement never depends on integer-to-f64 literal coercion. */
function sqlFloat(n: number): string {
  return Number.isInteger(n) ? n.toFixed(1) : String(n);
}

// ─────────────────────────────────────────────────────────────────────────────
// findPath: shortest path along stored lines
// ─────────────────────────────────────────────────────────────────────────────

/** One stored line: a twin's Geospatial LineString, `[lon, lat, alt?]` per
 *  vertex, plus the twin properties an `edgeFilter` reads. */
export interface PathLine {
  twinId: string;
  /** The property the line is stored in: a twin can hold more than one. */
  property?: string;
  coords: [number, number, number?][];
  props?: Record<string, unknown>;
}

export interface PathPoint {
  lon: number;
  lat: number;
}

/** A point, which snaps to the nearest point on the network, or a LINE
 *  twin's id, meaning anywhere on that line: the path leaves (or reaches) it
 *  wherever that is shortest. Chosen over "the vertex nearest the other end"
 *  because it stays well defined when both ends are lines or there are via
 *  points, and it is never longer. */
export type PathEnd = PathPoint | string;

export interface FindPathOptions {
  /** A vertex this close (metres, 3D) to another line's vertex or segment
   *  joins it. Default 5. */
  joinRadiusM?: number;
  /** Points to pass on the way, in order; each snaps like a point end. */
  via?: PathPoint[];
  /** Lines it returns false for are not part of the network. */
  edgeFilter?: (props: Record<string, unknown>) => boolean;
}

/** One run along one line. Vertex positions index that line's own `coords`;
 *  a fraction is a point along a segment (2.5 = halfway from vertex 2 to 3),
 *  where a T-junction or a snapped end landed mid-segment. */
export interface PathSegment {
  twinId: string;
  /** The line's `property`, when it has one. */
  property?: string;
  reverse: boolean;
  fromVertex: number;
  toVertex: number;
}

export type FindPathResult =
  | { segments: PathSegment[]; coords: [number, number, number?][]; lengthM: number }
  | { error: string };

interface Vtx {
  lon: number;
  lat: number;
  alt?: number;
}

/** 3D metres; altitude counts only when both ends have one. */
function dist3(a: Vtx, b: Vtx): number {
  const dz = a.alt !== undefined && b.alt !== undefined ? a.alt - b.alt : 0;
  return Math.hypot(haversineMeters(a.lat, a.lon, b.lat, b.lon), dz);
}

/** Nearest point to `p` on segment a-b, `t` in [0, 1] along it. Projected in
 *  local metres around `a` (equirectangular, exact enough over one segment). */
function projectOnSegment(a: Vtx, b: Vtx, p: Vtx): { t: number; at: Vtx; d: number } {
  const k = DEG * R_EARTH_M;
  const c = Math.cos(a.lat * DEG);
  const bx = (b.lon - a.lon) * k * c;
  const by = (b.lat - a.lat) * k;
  const px = (p.lon - a.lon) * k * c;
  const py = (p.lat - a.lat) * k;
  const len2 = bx * bx + by * by;
  const t = len2 > 0 ? Math.min(1, Math.max(0, (px * bx + py * by) / len2)) : 0;
  const at: Vtx = {
    lon: a.lon + t * (b.lon - a.lon),
    lat: a.lat + t * (b.lat - a.lat),
    alt: a.alt !== undefined && b.alt !== undefined ? a.alt + t * (b.alt - a.alt) : undefined,
  };
  return { t, at, d: dist3(p, at) };
}

type HeapItem = [dist: number, node: number];

function heapPush(h: HeapItem[], item: HeapItem): void {
  h.push(item);
  for (let i = h.length - 1; i > 0;) {
    const p = (i - 1) >> 1;
    if (h[p][0] <= h[i][0]) break;
    [h[p], h[i]] = [h[i], h[p]];
    i = p;
  }
}

function heapPop(h: HeapItem[]): HeapItem {
  const top = h[0];
  const last = h.pop()!;
  if (h.length > 0) {
    h[0] = last;
    for (let i = 0; ;) {
      const l = 2 * i + 1;
      let m = i;
      if (l < h.length && h[l][0] < h[m][0]) m = l;
      if (l + 1 < h.length && h[l + 1][0] < h[m][0]) m = l + 1;
      if (m === i) break;
      [h[m], h[i]] = [h[i], h[m]];
      i = m;
    }
  }
  return top;
}

/** Multi-source Dijkstra (stale heap entries skipped); stops at the first
 *  goal it settles. */
function shortestPath(
  adj: { to: number; w: number }[][],
  sources: number[],
  goals: Set<number>,
): { nodes: number[]; lengthM: number } | null {
  const dist = new Float64Array(adj.length).fill(Infinity);
  const prev = new Int32Array(adj.length).fill(-1);
  const heap: HeapItem[] = [];
  for (const s of sources) {
    dist[s] = 0;
    heapPush(heap, [0, s]);
  }
  while (heap.length > 0) {
    const [d, n] = heapPop(heap);
    if (d > dist[n]) continue;
    if (goals.has(n)) {
      const nodes: number[] = [];
      for (let x = n; x >= 0; x = prev[x]) nodes.push(x);
      return { nodes: nodes.reverse(), lengthM: d };
    }
    for (const { to, w } of adj[n]) {
      if (d + w < dist[to]) {
        dist[to] = d + w;
        prev[to] = n;
        heapPush(heap, [d + w, to]);
      }
    }
  }
  return null;
}

function describeEnd(e: PathEnd): string {
  return typeof e === 'string' ? `line ${e}` : `lat ${e.lat}, lon ${e.lon}`;
}

/**
 * Shortest path from `from` to `to` (through `opts.via` in order) along
 * stored lines, by 3D length. Pure: no I/O. No path, a bad end or an empty
 * network comes back as `{ error }`, not a throw; a line without at least two
 * finite `[lon, lat]` vertices is left out.
 *
 * Consecutive vertices of a line are its edges. A vertex within
 * `joinRadiusM` of another line's vertex joins them; one within `joinRadiusM`
 * of another line's segment INTERIOR splits that segment there (a
 * T-junction). A line joins itself the same way where it comes back (a loop
 * closing on its start), but only more than 2 x `joinRadiusM` further along
 * it, so a tight bend grows no chords. Lines that cross with no vertex near the crossing do not join
 * (an overpass looks the same from above). The path only ever runs along
 * stored segments, plus the at most `joinRadiusM` hop across a junction: no
 * chords, no invented geometry.
 *
 * Every line pair whose padded bounding boxes overlap is tested vertex by
 * segment, O(n^2) per pair: fine for a site's few hundred lines. A network of
 * tens of thousands of vertices would want a grid index.
 */
export function findPath(lines: PathLine[], from: PathEnd, to: PathEnd, opts: FindPathOptions = {}): FindPathResult {
  const joinM = finite(opts.joinRadiusM) && opts.joinRadiusM >= 0 ? opts.joinRadiusM : 5;
  const net = lines
    .filter(
      (l) =>
        Array.isArray(l.coords) &&
        l.coords.length >= 2 &&
        l.coords.every((c) => Array.isArray(c) && finite(c[0]) && finite(c[1])),
    )
    .filter((l) => !opts.edgeFilter || opts.edgeFilter(l.props ?? {}))
    .map((l) => ({
      twinId: l.twinId,
      property: l.property,
      v: l.coords.map(([lon, lat, alt]): Vtx => ({ lon, lat, alt: finite(alt) ? alt : undefined })),
    }));
  if (net.length === 0) {
    return {
      error:
        lines.length === 0
          ? 'No stored lines: there is no line network to follow.'
          : opts.edgeFilter
            ? 'No stored line passes the filter, so there is no network to follow.'
            : 'No stored line has usable coordinates, so there is no network to follow.',
    };
  }
  // Metres along each line to each vertex: how far a self-junction comes back.
  const cum = net.map(({ v }) => {
    let m = 0;
    return v.map((p, k) => (m += k > 0 ? dist3(v[k - 1], p) : 0));
  });

  const ends: PathEnd[] = [from, ...(opts.via ?? []), to];
  for (const e of ends) {
    if (typeof e !== 'string') {
      if (!finite(e?.lat) || !finite(e?.lon)) return { error: 'A path end or via point has no finite lat/lon.' };
    } else if (!net.some((l) => l.twinId === e)) {
      return {
        error: lines.some((l) => l.twinId === e)
          ? `Line ${e} is not part of the network: the filter left it out, or its coordinates are unusable.`
          : `${e} is not a stored line.`,
      };
    }
  }

  // A node is (line, pos): pos is a vertex index, or vertex + fraction for a
  // point inside a segment (T-junctions and snapped ends).
  const key = (line: number, pos: number) => `${line}:${pos}`;
  const splits = net.map(() => [] as { pos: number; at: Vtx }[]);
  const split = (line: number, seg: number, t: number, at: Vtx): string => {
    if (t <= 0) return key(line, seg);
    if (t >= 1) return key(line, seg + 1);
    splits[line].push({ pos: seg + t, at });
    return key(line, seg + t);
  };

  // ── junctions ────────────────────────────────────────────────────────────
  const links: { a: string; b: string; w: number }[] = [];
  const padLat = joinM / (DEG * R_EARTH_M);
  const boxes = net.map(({ v }): Box => {
    const lats = v.map((p) => p.lat);
    const lons = v.map((p) => p.lon);
    const padLon = padLat / Math.max(Math.cos(Math.max(...lats.map(Math.abs)) * DEG), 1e-6);
    return {
      south: Math.min(...lats) - padLat,
      north: Math.max(...lats) + padLat,
      west: Math.min(...lons) - padLon,
      east: Math.max(...lons) + padLon,
    };
  });
  for (let i = 0; i < net.length; i++) {
    for (let j = 0; j < net.length; j++) {
      const a = boxes[i];
      const b = boxes[j];
      if (a.south > b.north || b.south > a.north || a.west > b.east || b.west > a.east) continue;
      const other = net[j].v;
      // i === j is the line against itself: only where it comes back.
      const apart = (vi: number, along: number) => i !== j || Math.abs(along - cum[i][vi]) > 2 * joinM;
      net[i].v.forEach((p, vi) => {
        if (i <= j) {
          for (let vj = i === j ? vi + 1 : 0; vj < other.length; vj++) {
            const w = dist3(p, other[vj]);
            if (w <= joinM && apart(vi, cum[j][vj])) links.push({ a: key(i, vi), b: key(j, vj), w });
          }
        }
        for (let s = 0; s + 1 < other.length; s++) {
          const { t, at, d } = projectOnSegment(other[s], other[s + 1], p);
          if (d <= joinM && t > 0 && t < 1 && apart(vi, cum[j][s] + t * (cum[j][s + 1] - cum[j][s]))) {
            links.push({ a: key(i, vi), b: split(j, s, t, at), w: d });
          }
        }
      });
    }
  }

  // ── point ends snap to the nearest point on the network ──────────────────
  const endKeys = ends.map((e) => {
    if (typeof e === 'string') return null;
    let best = { d: Infinity, line: 0, seg: 0, t: 0, at: e as Vtx };
    net.forEach(({ v }, line) => {
      for (let seg = 0; seg + 1 < v.length; seg++) {
        const r = projectOnSegment(v[seg], v[seg + 1], e);
        if (r.d < best.d) best = { d: r.d, line, seg, t: r.t, at: r.at };
      }
    });
    return split(best.line, best.seg, best.t, best.at);
  });

  // ── graph: each line's vertices and splits in order, then the junctions ──
  const nodes: { line: number; pos: number; at: Vtx }[] = [];
  const index = new Map<string, number>();
  const adj: { to: number; w: number }[][] = [];
  const edge = (a: number, b: number, w: number) => {
    adj[a].push({ to: b, w });
    adj[b].push({ to: a, w });
  };
  net.forEach(({ v }, line) => {
    const chain = [...v.map((at, pos) => ({ pos, at })), ...splits[line]].sort((x, y) => x.pos - y.pos);
    let prev = -1;
    for (const { pos, at } of chain) {
      if (index.has(key(line, pos))) continue; // the same split twice
      const n = nodes.push({ line, pos, at }) - 1;
      adj.push([]);
      index.set(key(line, pos), n);
      if (prev >= 0) edge(prev, n, dist3(nodes[prev].at, at));
      prev = n;
    }
  });
  for (const { a, b, w } of links) edge(index.get(a)!, index.get(b)!, w);

  const nodeSets = ends.map((e, i) =>
    typeof e === 'string' ? nodes.flatMap((n, ni) => (net[n.line].twinId === e ? [ni] : [])) : [index.get(endKeys[i]!)!],
  );

  // ── one Dijkstra per leg; runs along one line become segments ───────────
  const segments: PathSegment[] = [];
  const coords: [number, number, number?][] = [];
  let lengthM = 0;
  const round4 = (x: number) => Math.round(x * 1e4) / 1e4;
  for (let leg = 0; leg + 1 < ends.length; leg++) {
    const path = shortestPath(adj, nodeSets[leg], new Set(nodeSets[leg + 1]));
    if (!path) {
      return {
        error:
          `No path from ${describeEnd(ends[leg])} to ${describeEnd(ends[leg + 1])}: ` +
          `they sit on parts of the network that do not join (no vertex within ${joinM} m of another line)` +
          `${opts.edgeFilter ? ' among the lines that pass the filter' : ''}.`,
      };
    }
    lengthM += path.lengthM;
    const ns = path.nodes.map((n) => nodes[n]);
    let start = 0;
    for (let i = 1; i <= ns.length; i++) {
      // A run goes on along chain edges only: same line, next node in chain
      // order. A junction hop (to another line, or back onto this one) ends
      // it; a one-node run is a pass-through junction.
      if (i < ns.length && ns[i].line === ns[start].line && Math.abs(path.nodes[i] - path.nodes[i - 1]) === 1) continue;
      if (i - 1 > start) {
        const { twinId, property } = net[ns[start].line];
        segments.push({
          twinId,
          ...(property !== undefined ? { property } : {}),
          reverse: ns[i - 1].pos < ns[start].pos,
          fromVertex: round4(ns[start].pos),
          toVertex: round4(ns[i - 1].pos),
        });
      }
      start = i;
    }
    for (const {
      at: { lon, lat, alt },
    } of ns) {
      const last = coords[coords.length - 1];
      if (last && last[0] === lon && last[1] === lat && last[2] === alt) continue;
      coords.push(alt === undefined ? [lon, lat] : [lon, lat, alt]);
    }
  }
  return { segments, coords, lengthM: Math.round(lengthM * 10) / 10 };
}

// ─────────────────────────────────────────────────────────────────────────────
// Zod schema + description
// ─────────────────────────────────────────────────────────────────────────────

const PATH_END = z.object({
  lat: z.number().optional().nullable().describe('Latitude, WGS84 degrees.'),
  lon: z.number().optional().nullable().describe('Longitude, WGS84 degrees.'),
  twinId: z
    .string()
    .optional()
    .nullable()
    .describe(
      'A twin instead of lat/lon: a line twin (a road, a pipeline) means anywhere on that line; any other placed twin means its position.',
    ),
});

// House rule (see twin.ts): never `.default()`, always `.optional().nullable()`
// plus a handler-side `?? fallback` — LangChain sends explicit `null`.
export const SPATIAL_TOOL_SCHEMAS = {
  find_twins_in: z.object({
    box: z
      .object({
        south: z.number().describe('Southern edge, WGS84 latitude degrees.'),
        west: z.number().describe('Western edge, WGS84 longitude degrees.'),
        north: z.number().describe('Northern edge, WGS84 latitude degrees.'),
        east: z.number().describe('Eastern edge, WGS84 longitude degrees.'),
      })
      .optional()
      .nullable()
      .describe('Axis-aligned lat/lon box. Give either box or radius, not both.'),
    radius: z
      .object({
        center: z
          .object({
            lat: z.number().optional().nullable().describe('Centre latitude, WGS84 degrees.'),
            lon: z.number().optional().nullable().describe('Centre longitude, WGS84 degrees.'),
            twinId: z
              .string()
              .optional()
              .nullable()
              .describe(
                'Use this placed twin as the centre instead of lat/lon (resolve a name to an id with search_twins first).',
              ),
          })
          .describe('Centre: either lat + lon, or twinId.'),
        meters: z.number().describe('Radius in METRES.'),
      })
      .optional()
      .nullable()
      .describe('Circle around a point or a twin. Give exactly one of box, radius, frustum.'),
    frustum: z
      .object({
        presenceId: z
          .string()
          .optional()
          .nullable()
          .describe(
            "Look through THIS presence's camera (a presenceId from get_player_context). Default: the asker's own camera.",
          ),
        farM: z
          .number()
          .optional()
          .nullable()
          .describe(
            "How far the view reaches, in METRES (default: enough to reach the ground from the camera's height, at least 2000).",
          ),
      })
      .optional()
      .nullable()
      .describe(
        "What a camera can see: the asker's (or the named presence's) latest 3D-viewer camera pose, opened by its field of view out to farM. Give exactly one of box, radius, frustum.",
      ),
    limit: z.number().optional().nullable().describe('Maximum number of twins to return, nearest first (default 50).'),
    asOf: z
      .string()
      .optional()
      .nullable()
      .describe('ISO-8601 instant to query the past, e.g. "2026-09-01T10:00:00Z". Static twins only.'),
    includeDynamic: z
      .boolean()
      .optional()
      .nullable()
      .describe('Include live moving (Dynamic) twins from telemetry. Default true; ignored when asOf is set.'),
  }),
  whats_in_my_view: z.object({
    farM: z
      .number()
      .optional()
      .nullable()
      .describe(
        "How far the view reaches, in METRES (default: enough to reach the ground from the camera's height, at least 2000).",
      ),
    limit: z
      .number()
      .optional()
      .nullable()
      .describe('Maximum number of twins to return, closest to the centre of the view first (default 50).'),
  }),
  find_path: z.object({
    from: PATH_END.describe('Start: lat + lon, or twinId.'),
    to: PATH_END.describe('End: lat + lon, or twinId.'),
    via: z
      .array(z.object({ lat: z.number(), lon: z.number() }))
      .optional()
      .nullable()
      .describe('Points to pass on the way, in order (WGS84 degrees). Use them to steer the route onto other lines.'),
    filter: z
      .object({
        property: z.string().describe('Numeric property of the line twins, e.g. "widthM".'),
        min: z.number().describe('Keep lines whose property is >= min.'),
      })
      .optional()
      .nullable()
      .describe('Use only lines whose twin has this numeric property >= min. Lines without the property are left out.'),
    lineProperty: z
      .string()
      .optional()
      .nullable()
      .describe('Use only lines stored in this property, e.g. "centerline". Default: every LineString property in the project.'),
    joinRadiusM: z
      .number()
      .optional()
      .nullable()
      .describe('How close, in METRES, a vertex must come to another line to join it (default 5).'),
  }),
} as const;

const FIND_TWINS_IN_BASE =
  'READ-ONLY spatial search: list the twins inside a geographic area, nearest first. ' +
  'Three shapes, give exactly one: box {south, west, north, east}, radius {center: {lat, lon} | {twinId}, meters}, ' +
  "or frustum {presenceId?, farM?} (what a camera currently sees; for the asker's own view prefer whats_in_my_view). " +
  'ALL coordinates are WGS84 decimal degrees and ALL distances are METRES. ' +
  'Covers placed STATIC twins (their authored position) plus live DYNAMIC twins (their latest telemetry pose); ' +
  'twins that were never placed and have no live pose are not returned. ' +
  'A match is by the twin ORIGIN POINT, not by mesh extents: a 300 m conveyor whose origin sits outside the radius is NOT returned, ' +
  'and one whose origin sits inside is returned whole. ' +
  'Each result carries twinId, displayName, dtmi, lat/lon/elevation, distanceM and bearingDeg from the centre of the search area. ' +
  'Use search_twins to turn a loose name into the twinId this tool takes as a centre.';

const WHATS_IN_MY_VIEW =
  "READ-ONLY: list the twins inside the ASKER's current 3D camera view, closest to the centre of the view first. " +
  'Use it for "what am I looking at", "what is in my view", "what is in front of me". ' +
  "It reads the camera pose the user's 3D viewer published (it publishes one each time they send a message while the viewer is open), " +
  "opens it by the camera's field of view out to farM METRES (default: enough to reach the ground from the camera's height, at least 2000), and returns the twins whose ORIGIN POINT falls inside, " +
  'each with offAxisDeg (0 = dead centre of the screen), distanceM and bearingDeg from the camera. ' +
  "get_focused_twins is the user's SELECTION, not their view; find_twins_in is for an explicit box or radius. " +
  'If there is no pose yet the reply says so: the user must open the 3D viewer and send a message from there. If the pose is old, the note says so and the answer may not match what they see now.';

const FIND_PATH =
  "READ-ONLY: the shortest path between two places along the project's stored LINES " +
  '(twins with a Geospatial LineString property: roads, pipelines, conveyors, walkways). ' +
  'Use it for "how do I get from A to B" and "a route from here to there". ' +
  'from and to are {lat, lon} (WGS84 degrees) or {twinId}: a line twin means anywhere on that line, any other placed twin means its position. ' +
  'Lines join where a vertex comes within joinRadiusM (default 5 m) of another line; lines that only cross, with no vertex near the crossing, do NOT join. ' +
  'Optional filter {property, min} keeps only lines whose twin has that numeric property >= min (e.g. {property: "widthM", min: 9}); ' +
  'optional via points steer the route. ' +
  'Returns lengthM (3D metres), the line twins used in order, segments {twinId, property, reverse, fromVertex, toVertex} ' +
  "(vertices index that property's line; a fractional vertex is a point along a segment), and startOffsetM/endOffsetM: how far each requested point is from the network. " +
  'It only follows stored lines and never invents geometry. Show the result with select_twins on the returned twinIds. ' +
  'When there is no path the reply says why.';

export const SPATIAL_TOOL_DESCRIPTIONS = {
  find_twins_in: `${FIND_TWINS_IN_BASE} ` + 'Optional asOf (ISO-8601) answers "what was here then" over static twins only.',
  whats_in_my_view: WHATS_IN_MY_VIEW,
  find_path: FIND_PATH,
} as const;

/** Same tools, for a caller with no SQL lane (the Turbot agent surface today):
 *  `asOf` can only be refused there, so neither the schema nor the description
 *  offers it. Pair with `SPATIAL_TOOL_SCHEMAS.find_twins_in.omit({ asOf: true })`. */
export const SPATIAL_TOOL_DESCRIPTIONS_LIVE_ONLY = {
  find_twins_in: FIND_TWINS_IN_BASE,
  whats_in_my_view: WHATS_IN_MY_VIEW,
} as const;

export type SpatialToolName = keyof typeof SPATIAL_TOOL_DESCRIPTIONS;

export type FindTwinsInArgs = z.infer<typeof SPATIAL_TOOL_SCHEMAS.find_twins_in>;
export type WhatsInMyViewArgs = z.infer<typeof SPATIAL_TOOL_SCHEMAS.whats_in_my_view>;
export type FindPathArgs = z.infer<typeof SPATIAL_TOOL_SCHEMAS.find_path>;

// ─────────────────────────────────────────────────────────────────────────────
// Handler
// ─────────────────────────────────────────────────────────────────────────────

interface Hit {
  twinId: string;
  displayName?: string;
  dtmi?: string;
  lat: number;
  lon: number;
  elevation: number;
  distanceM: number;
  bearingDeg: number;
  /** Frustum only: angle off the camera's view axis, 0 = dead centre. */
  offAxisDeg?: number;
  /** `seed` is a Dynamic twin's authored start pose, used only when telemetry
   *  has no live pose for it. It is where the twin renders until its stream
   *  reports, NOT a confirmed location. */
  source: 'static' | 'dynamic' | 'seed';
}

/** `system_config` key holding the instant this database's `twin_position`
 *  backfill last ran, micros since epoch. Written per database by the core
 *  module (`backfill_twin_position`, and again by `post_restore_normalize`
 *  after a database restore, with the restore's instant).
 *
 *  It is the only position-history floor a client can read, and it is due to
 *  be deleted with the rest of `reducers/twin_position.rs` at the prod copy —
 *  so `backfillInstant` returning null is an expected state, not a bug, and
 *  the caller says so instead of silently answering an uncovered instant. */
const BACKFILL_KEY = 'twin_position_backfilled_at';

/** The most `twin_position` rows one asOf query reads. */
const AS_OF_ROW_CAP = 5000;

/** Which twins are Dynamic, and the latest live pose of each that has one:
 *  what overrides a seed `twin_position` row, both as a result and as a
 *  search centre or path end. */
function dynamicPoses(conn: SpatialSources): {
  dynamicIds: Set<string>;
  liveByTwin: Map<string, TransformRowLike>;
} {
  const dynamicIds = new Set<string>();
  const byStream = new Map<string, string>(); // stream_name -> twin_id, Dynamic only
  for (const m of conn.core?.db.turbotwin_metadata?.iter() ?? []) {
    const mode = typeof m.locationMode === 'string' ? m.locationMode : m.locationMode?.tag;
    if (mode !== 'Dynamic') continue;
    dynamicIds.add(m.twinId);
    if (m.streamName) byStream.set(m.streamName, m.twinId);
  }
  const liveByTwin = new Map<string, TransformRowLike>();
  for (const t of conn.telemetry?.db.twin_transform?.iter() ?? []) {
    const id = byStream.get(t.streamName);
    if (id && !liveByTwin.has(id)) liveByTwin.set(id, t);
  }
  return { dynamicIds, liveByTwin };
}

export async function findTwinsIn(conn: SpatialSources, args: FindTwinsInArgs): Promise<string> {
  try {
    const { box, radius, frustum, limit, asOf, includeDynamic } = args;
    if ([box, radius, frustum].filter(Boolean).length !== 1) {
      return 'Give exactly one shape: box {south, west, north, east}, radius {center, meters} or frustum {presenceId?, farM?}.';
    }

    const core = conn.core ?? null;
    const notes: string[] = [];

    // ── who is Dynamic, and where is it really ─────────────────────────────
    // `twin_position` is NOT static-only. The core module writes a row for
    // EVERY twin whose metadata carries lat+lon, and a Dynamic twin keeps its
    // mode when it is placed: that row is the SEED pose it renders at until
    // its stream reports (the core module's `sync_twin_position` and
    // `apply_static_location`). Answering the seed as the twin's location is
    // wrong twice over: it puts a moving asset where it no longer is, and the
    // dedupe would then hide its real telemetry pose.
    const metadata = core?.db.turbotwin_metadata;
    const transforms = conn.telemetry?.db.twin_transform;
    const { dynamicIds, liveByTwin } = dynamicPoses(conn);

    // ── shape -> prefilter box + centre ────────────────────────────────────
    let prefilter: Box;
    let centerLat: number;
    let centerLon: number;
    let radiusM: number | null = null;
    let cam: ResolvedCamera | null = null;

    if (frustum) {
      const farM = frustum.farM ?? null;
      if (farM !== null && (!finite(farM) || farM <= 0)) return 'frustum.farM must be a positive number of metres.';
      const resolved = resolveCamera(conn, frustum.presenceId, farM);
      if (typeof resolved === 'string') return resolved;
      cam = resolved;
      centerLat = cam.lat;
      centerLon = cam.lon;
      prefilter = circleBoundingBox(cam.lat, cam.lon, cam.farM + PAD_M);
      if (cam.poseAgeSeconds !== null && cam.poseAgeSeconds > STALE_POSE_S) {
        notes.push(
          `This camera pose is ${ageInWords(cam.poseAgeSeconds)} old, so it may not be what they see now: the 3D viewer publishes a pose when they send a message with it open. Say so in the reply.`,
        );
      }
      if (cam.fovAssumed) {
        notes.push(
          `The viewer reported no field of view; ${DEFAULT_VFOV_DEG} deg vertical at ${DEFAULT_ASPECT.toFixed(2)} aspect was assumed.`,
        );
      }
    } else if (box) {
      const { south, west, north, east } = box;
      if (![south, west, north, east].every(finite)) {
        return 'Box edges must be finite numbers (WGS84 degrees).';
      }
      if (south > north || west > east) {
        return `Box is inverted: expected south <= north and west <= east, got south=${south} north=${north} west=${west} east=${east}. (Boxes crossing the antimeridian are not supported.)`;
      }
      prefilter = { south, west, north, east };
      centerLat = (south + north) / 2;
      centerLon = (west + east) / 2;
    } else {
      const r = radius!;
      if (!finite(r.meters) || r.meters <= 0) {
        return 'radius.meters must be a positive number of metres.';
      }
      radiusM = r.meters;
      if (finite(r.center?.lat) && finite(r.center?.lon)) {
        centerLat = r.center.lat as number;
        centerLon = r.center.lon as number;
      } else if (r.center?.twinId) {
        const id = r.center.twinId;
        // A Dynamic centre twin centres on its LIVE pose: "within 500 m of
        // truck-7" must mean where truck-7 is, not where it was parked when
        // someone placed it.
        const at = liveByTwin.get(id) ?? Array.from(core?.db.twin_position?.iter() ?? []).find((p) => p.twinId === id);
        if (!at) {
          if (!core?.db.twin_position) {
            return 'Cannot resolve a centre twin: no project connection with a twin_position table. Give center.lat and center.lon instead.';
          }
          return `Twin "${id}" has no position, so it cannot be the centre of a radius search. It may be unplaced, or a stream-only Dynamic twin.`;
        }
        centerLat = at.latitude;
        centerLon = at.longitude;
      } else {
        return 'radius.center needs either lat and lon, or twinId.';
      }
      prefilter = circleBoundingBox(centerLat, centerLon, radiusM);
    }

    let groundTested = 0;
    const keep = (lat: number, lon: number, elev: number): { d: number; off?: number } | null => {
      if (!inBox(prefilter, lat, lon)) return null;
      const d = haversineMeters(centerLat, centerLon, lat, lon);
      if (radiusM !== null && d > radiusM) return null;
      if (!cam) return { d };
      const off = frustumOffAxisDeg(cam, lat, lon, elev);
      if (off === null) return null;
      if (elev === 0) groundTested++;
      return { d, off: Math.round(off * 10) / 10 };
    };

    // ── static twins ───────────────────────────────────────────────────────
    const hits: Hit[] = [];
    let statics: TwinPositionRow[] = [];

    if (asOf) {
      const iso = validateTimestamp(asOf);
      if (!conn.temporal) {
        return 'Historical (asOf) spatial queries need the SQL lane, which is not wired into this caller. Ask without asOf for the current positions.';
      }
      const backfilled = backfillInstant(core);
      if (backfilled === null) {
        notes.push(
          'This database records no twin_position backfill instant, so how far back position history reaches is unknown — an empty result may mean the instant predates the data rather than that nothing was there.',
        );
      }
      // `validateTimestamp` makes the zone suffix OPTIONAL, and `Date.parse`
      // reads a suffix-less date-time as LOCAL time while the SQL literal
      // below is read as UTC. Compare the same instant the server will.
      const asOfMs = Date.parse(/(Z|[+-]\d{2}:\d{2})$/.test(iso) ? iso : `${iso}Z`);
      if (backfilled !== null && asOfMs < backfilled) {
        // No older source holds positions, so the boundary is the answer.
        return `The twin_position table does not cover ${iso}: this project's positions were last backfilled at ${new Date(backfilled).toISOString()}, and there is no position history before that. Ask for a later instant, or for the current positions.`;
      }
      // AS OF goes BEFORE the WHERE, and the projection is ignored on a
      // temporal query (the engine returns __system_time__ plus every column,
      // keyed by the RAW snake_case names).
      // The temporal scan reads at most AS_OF_ROW_CAP rows, in no set order.
      // When the box holds more, the answer says so, so the caller narrows it.
      const sql =
        `SELECT * FROM twin_position AS OF '${iso}'` +
        ` WHERE latitude >= ${sqlFloat(prefilter.south)} AND latitude <= ${sqlFloat(prefilter.north)}` +
        ` AND longitude >= ${sqlFloat(prefilter.west)} AND longitude <= ${sqlFloat(prefilter.east)}` +
        ` LIMIT ${AS_OF_ROW_CAP}`;
      const res = await executeTemporalSql(conn.temporal.config, conn.temporal.coreModule, sql);
      if (res.error) return `Failed to query twin positions as of ${iso}: ${res.error}`;
      if (res.rows.length >= AS_OF_ROW_CAP) {
        notes.push(
          `The search area held ${AS_OF_ROW_CAP} or more twins at that time, and this answer used only ${AS_OF_ROW_CAP} of them, in no set order: the nearest twins and the count may be missing. Narrow the area for a full answer.`,
        );
      }
      statics = res.rows
        .map((r) => {
          const row = r as Record<string, unknown>;
          return {
            twinId: String(row.twin_id ?? row.twinId ?? ''),
            latitude: Number(row.latitude),
            longitude: Number(row.longitude),
            elevation: Number(row.elevation ?? 0),
          };
        })
        .filter((r) => r.twinId && finite(r.latitude) && finite(r.longitude));
      notes.push(`Positions as of ${iso}; display names and models are read from the CURRENT project state.`);
    } else if (core?.db.twin_position) {
      statics = Array.from(core.db.twin_position.iter());
    } else {
      notes.push(
        'Static twin positions were unavailable (no core connection, or a core module published before the twin_position table).',
      );
    }

    // ── dynamic twins ──────────────────────────────────────────────────────
    // Runs BEFORE the static pass so a Dynamic twin's live pose wins over its
    // seed row, whether or not that seed falls inside the shape: a truck that
    // has driven out of the area must not still answer from where it started.
    const wantDynamic = includeDynamic ?? true;
    if (wantDynamic && asOf) {
      notes.push('Dynamic (live telemetry) twins, and their seed positions, are not included in an asOf query.');
      if (!metadata) {
        notes.push(
          'Without a live core connection they could not be identified, so a moving twin may still appear here at its seed position.',
        );
      }
    } else if (wantDynamic) {
      if (!transforms || !metadata) {
        notes.push(
          'Dynamic twins were unavailable (no telemetry connection, or no metadata to match streams to twins); only static twins are listed.',
        );
      } else {
        for (const [twinId, t] of liveByTwin) {
          const k = keep(t.latitude, t.longitude, t.elevation);
          if (k === null) continue;
          hits.push({
            twinId,
            lat: t.latitude,
            lon: t.longitude,
            elevation: t.elevation,
            distanceM: Math.round(k.d * 10) / 10,
            bearingDeg: Math.round(bearingDegrees(centerLat, centerLon, t.latitude, t.longitude) * 10) / 10,
            offAxisDeg: k.off,
            source: 'dynamic',
          });
        }
      }
    }

    // ── static twins, plus the seed rows telemetry did not cover ───────────
    let seeds = 0;
    for (const p of statics) {
      const isDynamic = dynamicIds.has(p.twinId);
      // Drop a Dynamic twin's seed row when the live pose already answered for
      // it, when the caller asked for static twins only, or on an asOf query
      // (whose note promises static twins only).
      if (isDynamic && (asOf || !wantDynamic || liveByTwin.has(p.twinId))) continue;
      const k = keep(p.latitude, p.longitude, p.elevation);
      if (k === null) continue;
      if (isDynamic) seeds++;
      hits.push({
        twinId: p.twinId,
        lat: p.latitude,
        lon: p.longitude,
        elevation: p.elevation,
        distanceM: Math.round(k.d * 10) / 10,
        bearingDeg: Math.round(bearingDegrees(centerLat, centerLon, p.latitude, p.longitude) * 10) / 10,
        offAxisDeg: k.off,
        source: isDynamic ? 'seed' : 'static',
      });
    }
    if (seeds > 0) {
      notes.push(
        `${seeds} Dynamic twin(s) have no live telemetry pose right now and are listed at their SEED position (source "seed"): where they render until their stream reports, not a confirmed location.`,
      );
    }
    if (groundTested > 0) {
      notes.push(`${groundTested} twin(s) have no authored elevation and were tested against the horizontal field of view only.`);
    }

    // ── decorate, sort, slice ──────────────────────────────────────────────
    // One scan for the whole page, same cost as list_twins / search_twins.
    const names = core ? buildTwinDisplayNameMap(core.db) : new Map<string, string>();
    const dtmis = new Map<string, string>();
    for (const t of core?.db.digital_twin?.iter() ?? []) dtmis.set(t.twinId, t.dtmi);
    for (const h of hits) {
      h.displayName = names.get(h.twinId);
      h.dtmi = dtmis.get(h.twinId);
    }

    // Frustum: what is nearest the centre of the screen answers "what am I
    // looking at" better than what is nearest the camera.
    hits.sort((a, b) => (cam ? a.offAxisDeg! - b.offAxisDeg! : 0) || a.distanceM - b.distanceM);
    const n = limit ?? 50;
    const limited = hits.slice(0, n);

    return safeJson({
      shape: cam ? 'frustum' : box ? 'box' : 'radius',
      center: { lat: centerLat, lon: centerLon },
      radiusM,
      camera: cam
        ? {
            presenceId: cam.presenceId,
            source: cam.source,
            lat: cam.lat,
            lon: cam.lon,
            elev: cam.elev,
            headingDeg: cam.headingDeg,
            pitchDeg: cam.pitchDeg,
            vfovDeg: cam.vfovDeg,
            aspect: cam.aspect,
            farM: cam.farM,
            poseAgeSeconds: cam.poseAgeSeconds,
          }
        : null,
      prefilterBox: prefilter,
      asOf: asOf ?? null,
      totalCount: hits.length,
      returned: limited.length,
      twins: limited,
      note: notes.length
        ? `${notes.join(' ')} Matches are by twin origin point, not mesh extents.`
        : 'Matches are by twin origin point, not mesh extents.',
    });
  } catch (err) {
    return `Failed to find twins in area: ${errStr(err)}`;
  }
}

/** The frustum shape bound to the asker's own camera. */
export function whatsInMyView(conn: SpatialSources, args: WhatsInMyViewArgs): Promise<string> {
  return findTwinsIn(conn, { frustum: { farM: args.farM }, limit: args.limit });
}

/** This database's `twin_position` backfill instant as epoch millis, or null when the
 *  key (or the whole system_config table) is not readable. */
function backfillInstant(core: SpatialCoreConnectionLike | null): number | null {
  for (const row of core?.db.system_config?.iter() ?? []) {
    if (row.configKey !== BACKFILL_KEY) continue;
    const micros = Number(row.configValue);
    return Number.isFinite(micros) ? micros / 1000 : null;
  }
  return null;
}

/**
 * `find_path` over the project's stored lines: every `complex_property` row
 * holding a Geospatial LineString (optionally one property name only), fed
 * to `findPath`. Read-only, from the db handed in (`readPathNetwork` reads
 * its rows one-off). A twinId end that is a line stays a line; any other twin resolves to
 * its position, a Dynamic twin to its live pose first (as `find_twins_in`
 * centres do).
 */
export async function findPathTool(conn: SpatialSources, args: FindPathArgs): Promise<string> {
  try {
    const core = conn.core;
    const rows = core?.db.complex_property;
    if (!rows) return 'Stored lines are unavailable: no core connection, or no complex_property table.';
    const lines: PathLine[] = [];
    let multi = 0;
    for (const r of rows.iter()) {
      const geo = r.value?.tag === 'Geospatial' ? r.value.value : null;
      if (args.lineProperty && r.name !== args.lineProperty) continue;
      if (geo?.tag === 'MultiLineString') multi++;
      if (geo?.tag !== 'LineString') continue;
      lines.push({
        twinId: r.twinId,
        property: r.name,
        coords: (geo.value?.coordinates ?? []).map((p): [number, number, number?] => [
          p.longitude,
          p.latitude,
          p.altitude ?? undefined,
        ]),
      });
    }

    const notes: string[] = [];
    if (multi > 0) notes.push(`${multi} MultiLineString value(s) were left out: find_path follows LineStrings only.`);
    let edgeFilter: FindPathOptions['edgeFilter'];
    if (args.filter) {
      const { property, min } = args.filter;
      if (!core.db.twin_property) return `Cannot apply the ${property} filter: twin properties are not readable here.`;
      const values = new Map<string, number>();
      const found = findTwinPropertyValues(
        core as unknown as TwinCoreConnectionLike,
        lines.map((l) => l.twinId),
        property,
      );
      for (const [id, { value: raw }] of found) {
        const n = typeof raw === 'number' ? raw : typeof raw === 'string' && raw.trim() !== '' ? Number(raw) : NaN;
        if (Number.isFinite(n)) values.set(id, n);
      }
      for (const l of lines) l.props = { [property]: values.get(l.twinId) };
      const missing = new Set(lines.map((l) => l.twinId).filter((id) => !values.has(id))).size;
      if (missing > 0) notes.push(`${missing} line twin(s) have no numeric ${property} and were left out.`);
      edgeFilter = (props) => typeof props[property] === 'number' && (props[property] as number) >= min;
    }

    const { liveByTwin } = dynamicPoses(conn);
    const resolveEnd = (e: FindPathArgs['from'], label: string): PathEnd | { error: string } => {
      if (finite(e?.lat) && finite(e?.lon)) return { lat: e.lat as number, lon: e.lon as number };
      const id = e?.twinId;
      if (!id) return { error: `${label} needs either lat and lon, or twinId.` };
      if (lines.some((l) => l.twinId === id)) return id;
      const at = liveByTwin.get(id) ?? Array.from(core.db.twin_position?.iter() ?? []).find((p) => p.twinId === id);
      if (!at)
        return { error: `Twin "${id}" is neither a stored line nor a placed twin, so it cannot be the ${label} of a path.` };
      return { lat: at.latitude, lon: at.longitude };
    };
    const from = resolveEnd(args.from, 'start');
    if (typeof from === 'object' && 'error' in from) return from.error;
    const to = resolveEnd(args.to, 'end');
    if (typeof to === 'object' && 'error' in to) return to.error;

    const res = findPath(lines, from, to, {
      joinRadiusM: args.joinRadiusM ?? undefined,
      // zod infers every key optional without strictNullChecks; findPath
      // rejects a via point with no finite lat/lon itself.
      via: (args.via ?? undefined) as PathPoint[] | undefined,
      edgeFilter,
    });
    if ('error' in res) return [res.error, ...notes].join(' ');

    const offsetM = (e: PathEnd, c: [number, number, number?]) =>
      typeof e === 'string' ? 0 : Math.round(haversineMeters(e.lat, e.lon, c[1], c[0]) * 10) / 10;
    const names = buildTwinDisplayNameMap(core.db);
    return safeJson({
      lengthM: res.lengthM,
      twins: [...new Set(res.segments.map((s) => s.twinId))].map((twinId) => ({ twinId, displayName: names.get(twinId) })),
      segments: res.segments,
      startOffsetM: offsetM(from, res.coords[0]),
      endOffsetM: offsetM(to, res.coords[res.coords.length - 1]),
      ...(notes.length > 0 ? { note: notes.join(' ') } : {}),
    });
  } catch (err) {
    return `Failed to find a path: ${errStr(err)}`;
  }
}
