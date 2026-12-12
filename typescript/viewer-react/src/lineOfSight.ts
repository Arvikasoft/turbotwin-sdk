/**
 * Drive a drawn line: its vertices as a `flyAlongPath` route at eye height.
 * Eye height is added to the authored elevation; a vertex without one is
 * refused, never flown at datum zero.
 * A closed line is passed pre-closed (`closePath(vertices, true)`), so it is
 * driven once around and back to its start; a MultiLineString part is just
 * that part's vertex list.
 */
// The mean Earth radius (IUGG), the value of the SDK's haversine. Kept here so
// that this package does not load the SDK root at run time for one number.
const R_EARTH_M = 6371008.8;
import type { GeoPathPoint } from './protocol';
import type { GeoVertex } from './map/geoValue';

export const DEFAULT_EYE_HEIGHT_M = 4;
/** 40 km/h. */
export const DEFAULT_SPEED_MPS = 11.1;

/** Drive time at `speedMps`, never under 3 s. */
export function driveDurationMillis(lengthM: number, speedMps = DEFAULT_SPEED_MPS): number {
  return Math.max(3000, Math.round((lengthM / speedMps) * 1000));
}

/** Metres from the first vertex to each vertex, 3D in an equirectangular ENU
 *  frame at the mean latitude; a missing `elev` counts as flat. */
export function cumulativeM(vs: readonly GeoVertex[]): number[] {
  const rad = Math.PI / 180;
  const kx = R_EARTH_M * Math.cos((vs.reduce((s, v) => s + v.lat, 0) / vs.length) * rad) * rad;
  const ky = R_EARTH_M * rad;
  const out = [0];
  for (let i = 1; i < vs.length; i++) {
    const a = vs[i - 1];
    const b = vs[i];
    const dz = (b.elev ?? 0) - (a.elev ?? 0);
    out.push(out[i - 1] + Math.hypot((b.lon - a.lon) * kx, (b.lat - a.lat) * ky, dz));
  }
  return out;
}

/** The route in viewer units plus its length in metres (3D, along the line in
 *  an equirectangular ENU frame at the mean latitude). Throws on fewer than 2
 *  vertices or a vertex without `elev`: never flown at datum zero. */
export function lineOfSightPath(
  vertices: readonly GeoVertex[],
  {
    reverse = false,
    eyeHeightM = DEFAULT_EYE_HEIGHT_M,
  }: { reverse?: boolean; eyeHeightM?: number } = {},
): { points: GeoPathPoint[]; lengthM: number } {
  if (vertices.length < 2) throw new Error('A drive needs at least 2 vertices');
  if (vertices.some((v) => v.elev == null)) throw new Error('No elevation on this line');
  const vs = reverse ? [...vertices].reverse() : vertices;
  const lengthM = cumulativeM(vs)[vs.length - 1];
  const points = vs.map((v) => ({
    latE7: Math.round(v.lat * 1e7),
    lonE7: Math.round(v.lon * 1e7),
    elevMilli: Math.round((v.elev! + eyeHeightM) * 1000),
  }));
  return { points, lengthM };
}
