// Pure helpers for drawing a path: the colour of each segment, which points get
// a small waypoint marker, and the arrows along it. No imports at all, so its test
// (Vitest, node environment, no DOM) can load this file.

/** The colour of segment `index` in a path of `total` points: blue (oldest) to green (newest). */
export function traceSegmentColor(index: number, total: number): string {
  const t = index / Math.max(total - 1, 1);
  const r = Math.round(33 + t * (76 - 33));
  const g = Math.round(150 + t * (175 - 150));
  const b = Math.round(243 + t * (80 - 243));
  return `rgb(${r}, ${g}, ${b})`;
}

/** The indices of the points that get a small waypoint marker, in ascending order: every
 *  `Math.ceil(total / 10)`th point between the first and the last (nine at most). None for
 *  a path of ten points or fewer. */
export function traceWaypointIndices(total: number): number[] {
  if (total <= 10) return [];
  const step = Math.ceil(total / 10);
  const indices: number[] = [];
  for (let i = step; i < total - 1; i += step) indices.push(i);
  return indices;
}

/** An arrow on a path: where it sits and which way it points. */
export interface TraceArrow {
  /** Its segment runs from point `index` to point `index + 1`. */
  index: number;
  /** The middle of the segment as the map draws it: halfway on the Web Mercator map, which is
   *  not halfway in latitude. */
  latitude: number;
  longitude: number;
  /** Degrees clockwise from up on the map, the way the segment runs. */
  rotation: number;
}

// The Web Mercator map's y of a latitude, and back (radians).
const mercatorY = (lat: number) => Math.log(Math.tan(Math.PI / 4 + lat / 2));
const mercatorLat = (y: number) => 2 * Math.atan(Math.exp(y)) - Math.PI / 2;
const RAD = Math.PI / 180;

/** An arrow in the middle of each segment of a path, pointing the way the path runs. A segment
 *  of no length gets none. The rotation is the angle on the map, which stays the same at every
 *  zoom; it differs from the compass bearing away from the equator. */
export function traceArrows(
  points: readonly { latitude: number; longitude: number }[],
): TraceArrow[] {
  const arrows: TraceArrow[] = [];
  for (let index = 0; index < points.length - 1; index++) {
    const a = points[index];
    const b = points[index + 1];
    const ya = mercatorY(a.latitude * RAD);
    const yb = mercatorY(b.latitude * RAD);
    const dx = (b.longitude - a.longitude) * RAD;
    const dy = yb - ya;
    if (!Number.isFinite(dx) || !Number.isFinite(dy) || (dx === 0 && dy === 0)) continue;
    arrows.push({
      index,
      latitude: mercatorLat((ya + yb) / 2) / RAD,
      longitude: (a.longitude + b.longitude) / 2,
      rotation: (((Math.atan2(dx, dy) / RAD) % 360) + 360) % 360,
    });
  }
  return arrows;
}
