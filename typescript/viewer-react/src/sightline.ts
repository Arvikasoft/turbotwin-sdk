/**
 * The Sightline tool's host side, as pure functions: the panel state the
 * viewer's `sightlineChanged` and `pathProgress` drive, the mapping between a
 * station on the line and the running flight, cutting a line at a station,
 * and the per-browser settings. The viewer owns the cursor and the camera;
 * ViewerPage and SightlinePanel own the chrome.
 */
import type { GeoVertex } from './map/geoValue';
import type { PathProgressMessage, SightlineChangedMessage } from './protocol';
import { DEFAULT_EYE_HEIGHT_M, cumulativeM } from './lineOfSight';

export interface SightlinePrefs {
  eyeHeightM: number;
  speedMps: number;
  /** Travel toward the line's first vertex. */
  reverse: boolean;
  /** The look-at twin, null = along the road. */
  targetTwinId: string | null;
}

export const DEFAULT_SIGHTLINE_PREFS: SightlinePrefs = {
  eyeHeightM: DEFAULT_EYE_HEIGHT_M,
  speedMps: 40 / 3.6,
  reverse: false,
  targetTwinId: null,
};

/** A line the tool names: `totalM` along its vertices. `fromViewer` = the
 *  viewer locked it (a click); false = the host did (a Drive row). */
export interface SightlineLine {
  twinId: string;
  propertyName: string;
  part: number | null;
  totalM: number;
  elevationOk: boolean;
  fromViewer: boolean;
}

/** A running drive from station `fromM` toward `toM` (0 or the line's total). */
export interface SightlineFlight {
  id: number;
  fromM: number;
  toM: number;
}

export interface SightlineState {
  armed: boolean;
  hover: SightlineLine | null;
  line: SightlineLine | null;
  /** The locked start, metres along `line`. */
  startM: number;
  /** Where the cursor is along `hover`, metres: the readout before a start is placed. */
  hoverM: number;
  /** Where the last drive arrived, metres along `line`; null until one completes,
   *  cleared by a seek, a new lock or the next drive. Play then means play again. */
  endedM: number | null;
  flight: SightlineFlight | null;
  progress: PathProgressMessage | null;
  /** The pick-in-scene button: the next selected twin becomes the target. */
  picking: boolean;
  /** Start a drive as soon as the panel can (a Drive row). */
  autoplay: boolean;
  prefs: SightlinePrefs;
}

export type SightlineAction =
  | { type: 'arm' }
  | { type: 'disarm' }
  | { type: 'changed'; msg: SightlineChangedMessage }
  | { type: 'lock'; line: SightlineLine; startM: number; reverse: boolean; autoplay?: boolean }
  | { type: 'seek'; m: number }
  | { type: 'flying'; flight: SightlineFlight }
  | { type: 'progress'; msg: PathProgressMessage }
  | { type: 'ended'; id: number; completed?: boolean }
  | { type: 'autoplayed' }
  | { type: 'prefs'; prefs: Partial<SightlinePrefs> }
  | { type: 'picking'; on: boolean }
  | { type: 'target'; twinId: string | null };

export const initSightline = (prefs: SightlinePrefs = DEFAULT_SIGHTLINE_PREFS): SightlineState => ({
  armed: false,
  hover: null,
  line: null,
  startM: 0,
  hoverM: 0,
  endedM: null,
  flight: null,
  progress: null,
  picking: false,
  autoplay: false,
  prefs,
});

const lineOf = (m: SightlineChangedMessage): SightlineLine => ({
  twinId: m.twinId,
  propertyName: m.propertyName,
  part: m.part,
  totalM: m.totalM,
  elevationOk: m.elevationOk,
  fromViewer: true,
});

export function sightlineReducer(s: SightlineState, a: SightlineAction): SightlineState {
  switch (a.type) {
    case 'arm':
      return { ...initSightline(s.prefs), armed: true };
    case 'disarm':
      return initSightline(s.prefs);
    case 'changed': {
      const m = a.msg;
      // The viewer left the tool (Escape with nothing locked, another tool).
      if (s.armed && !m.armed) return initSightline(s.prefs);
      if (!s.armed || s.flight) return s;
      if (m.state === 'locked')
        return { ...s, hover: null, line: lineOf(m), startM: m.alongM, endedM: null };
      // The viewer never posts `hover` while it holds a lock, so a hover
      // after a viewer lock means Escape cleared it with the cursor on a line.
      if (m.state === 'hover')
        return {
          ...s,
          hover: lineOf(m),
          hoverM: m.alongM,
          ...(s.line?.fromViewer && { line: null, startM: 0, endedM: null }),
        };
      // `none`: the viewer cleared its own lock (Escape), or nothing is under
      // the cursor. A lock the host placed is not the viewer's to clear.
      return { ...s, hover: null, ...(s.line?.fromViewer && { line: null, startM: 0 }) };
    }
    case 'lock':
      return {
        ...s,
        armed: true,
        hover: null,
        line: a.line,
        startM: clamp(a.startM, 0, a.line.totalM),
        endedM: null,
        flight: null,
        progress: null,
        autoplay: !!a.autoplay,
        prefs: { ...s.prefs, reverse: a.reverse },
      };
    case 'seek':
      return s.line && !s.flight ? { ...s, startM: clamp(a.m, 0, s.line.totalM), endedM: null } : s;
    case 'flying':
      return { ...s, flight: a.flight, progress: null, endedM: null };
    case 'progress':
      return s.flight ? { ...s, progress: a.msg } : s;
    case 'ended':
      return s.flight?.id === a.id
        ? { ...s, flight: null, progress: null, endedM: a.completed ? s.flight.toM : null }
        : s;
    case 'autoplayed':
      return { ...s, autoplay: false };
    case 'prefs':
      return { ...s, prefs: { ...s.prefs, ...a.prefs } };
    case 'picking':
      return { ...s, picking: a.on };
    case 'target':
      return { ...s, picking: false, prefs: { ...s.prefs, targetTwinId: a.twinId } };
  }
}

const clamp = (v: number, lo: number, hi: number) => Math.min(hi, Math.max(lo, v));

/** Whether the drive is moving (a fresh flight counts before its first progress). */
export const isPlaying = (s: SightlineState) => !!s.flight && (s.progress?.playing ?? true);

/** The camera's station along the line: where the flight is, where the last
 *  one arrived, or the start. */
export function stationM(s: SightlineState): number {
  const f = s.flight;
  const p = s.progress;
  if (!f) return s.endedM ?? s.startM;
  if (!p || p.totalM <= 0) return s.startM;
  return f.fromM + (f.toM - f.fromM) * clamp(p.alongM / p.totalM, 0, 1);
}

/** A station as `setPathPlayback.positionMilli` on the running flight (mm
 *  along the flown path, clamped to it); null when nothing is flying yet. */
export function seekPositionMilli(s: SightlineState, m: number): number | null {
  const f = s.flight;
  const p = s.progress;
  if (!f || !p || f.toM === f.fromM) return null;
  return Math.round(clamp((m - f.fromM) / (f.toM - f.fromM), 0, 1) * p.totalM * 1000);
}

/** The point at fraction `f` (0..1) of the line's length; `elev` is
 *  interpolated, null when either end lacks one. */
export function pointAtFraction(vs: readonly GeoVertex[], f: number): GeoVertex {
  const cum = cumulativeM(vs);
  const at = clamp(f, 0, 1) * cum[cum.length - 1];
  let i = 1;
  while (i < vs.length - 1 && cum[i] < at) i++;
  const a = vs[i - 1];
  const b = vs[i];
  const seg = cum[i] - cum[i - 1];
  const t = seg > 0 ? clamp((at - cum[i - 1]) / seg, 0, 1) : 0;
  return {
    lat: a.lat + (b.lat - a.lat) * t,
    lon: a.lon + (b.lon - a.lon) * t,
    elev: a.elev != null && b.elev != null ? a.elev + (b.elev - a.elev) * t : null,
  };
}

/** The line from fraction `f` to its end in travel order (to its first
 *  vertex when `reverse`): the interpolated point, then the vertices beyond
 *  it. Fewer than 2 points = nothing left to drive that way. */
export function cutLine(vs: readonly GeoVertex[], f: number, reverse: boolean): GeoVertex[] {
  const cum = cumulativeM(vs);
  const total = cum[cum.length - 1];
  const at = clamp(f, 0, 1) * total;
  const eps = 1e-6 * total;
  const p = pointAtFraction(vs, f);
  const rest = reverse
    ? vs.filter((_, i) => cum[i] < at - eps).reverse()
    : vs.filter((_, i) => cum[i] > at + eps);
  return rest.length ? [p, ...rest] : [];
}

/** Straight 3D distance in metres (equirectangular, fine at site scale). */
export const straightDistanceM = (a: GeoVertex, b: GeoVertex) => cumulativeM([a, b])[1];

const PREFS_KEY = 'tt-sightline';

/** Stored settings, each field falling back to its default when absent or bad. */
export function parseSightlinePrefs(raw: string | null): SightlinePrefs {
  let v: Partial<Record<keyof SightlinePrefs, unknown>> = {};
  try {
    v = raw ? JSON.parse(raw) : {};
  } catch {
    // Corrupt: defaults.
  }
  const d = DEFAULT_SIGHTLINE_PREFS;
  const pos = (x: unknown, dflt: number) =>
    typeof x === 'number' && Number.isFinite(x) && x > 0 ? x : dflt;
  return {
    eyeHeightM: pos(v?.eyeHeightM, d.eyeHeightM),
    speedMps: pos(v?.speedMps, d.speedMps),
    reverse: v?.reverse === true,
    targetTwinId: typeof v?.targetTwinId === 'string' ? v.targetTwinId : null,
  };
}

/** Storage can throw (blocked site data, some private windows); the page must not. */
export function loadSightlinePrefs(): SightlinePrefs {
  try {
    return parseSightlinePrefs(localStorage.getItem(PREFS_KEY));
  } catch {
    return DEFAULT_SIGHTLINE_PREFS;
  }
}

export function saveSightlinePrefs(p: SightlinePrefs) {
  try {
    localStorage.setItem(PREFS_KEY, JSON.stringify(p));
  } catch {
    // Not persisted; the settings still hold for this page.
  }
}
