/**
 * The History panel's live trail (#720): which moving twins get one, and the
 * trail config each of them is sent with.
 *
 * A live trail is a moving window. The viewer seeds it from saved history, then
 * appends every live position of the twin's stream, drops points older than the
 * window and fades the line to nothing at the old end (`trail.live`, protocol
 * 37). Its window is in minutes, as in the desktop app's location trail:
 * slider 1–120, default 10, and a typed value up to 24 h. Points are 2 s apart, the desktop app's density (300 samples per
 * 10 min), so a longer window keeps its detail until the server's 500-sample cap.
 *
 * Pure (no React, no SDK), so it is unit-tested in `liveTrail.test.mjs`.
 */
import type { TrailConfig } from './TwinViewerHost';

/** The live trail's window in minutes: slider range, typed maximum and default. */
export const LIVE_TRAIL_MINUTES = { min: 1, sliderMax: 120, max: 1440, default: 10 } as const;

/** Spacing of the history points a live trail is seeded with (seconds). */
export const LIVE_TRAIL_INTERVAL_SEC = 2;

/** All moving twins, or only the selected one. */
export type LiveTrailScope = 'all' | 'selected';

/** A twin a trail can follow: its id, its location stream and its trail colour. */
export interface TrailTwin {
  twinId: string;
  streamName: string;
  color: [number, number, number];
}

/** A window in whole minutes inside the allowed range; anything unreadable is the default. */
export function clampLiveMinutes(minutes: number): number {
  if (!Number.isFinite(minutes)) return LIVE_TRAIL_MINUTES.default;
  return Math.min(LIVE_TRAIL_MINUTES.max, Math.max(LIVE_TRAIL_MINUTES.min, Math.round(minutes)));
}

/**
 * The trail configs for a live trail: one per moving twin with `scope` `'all'`,
 * or just the selected twin with `'selected'` (none while no moving twin is
 * selected). `nonce` is the panel's refresh generation (a new value re-seeds
 * the history).
 */
export function liveTrailConfigs(
  twins: readonly TrailTwin[],
  scope: LiveTrailScope,
  selectedTwinId: string | null,
  minutes: number,
  nonce: number,
): TrailConfig[] {
  const shown = scope === 'all' ? twins : twins.filter((t) => t.twinId === selectedTwinId);
  const rangeMinutes = clampLiveMinutes(minutes);
  return shown.map((t) => ({
    trailId: t.streamName,
    streamName: t.streamName,
    rangeMinutes,
    intervalSec: LIVE_TRAIL_INTERVAL_SEC,
    colorRgb: t.color,
    nonce,
    live: true,
  }));
}
