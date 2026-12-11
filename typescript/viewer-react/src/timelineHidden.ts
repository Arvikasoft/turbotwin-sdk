/**
 * Timeline maths for the viewer's development-schedule slider.
 *
 * Generic over any twin carrying DTDL `plannedStart` / `plannedEnd` dateTime
 * properties (mine plan sections and levels are the first users). Pure — no
 * React, no SpacetimeDB — so `timelineHidden.test.mjs` can pin the rule that
 * decides what the viewer hides.
 */

/** A twin with a schedule. Millis since the Unix epoch. `plannedEnd` is
 *  optional: with one, the twin is present only in `[plannedStart, plannedEnd)`;
 *  without one it stays visible forever after its start. That half-open window
 *  is what lets superseding geometry work — publish v1's end == v2's start and
 *  exactly one version renders at any date. */
export interface PlannedTwin {
  twinId: string;
  plannedStart: number;
  plannedEnd?: number;
}

/** One day in millis — the slider's step and its zero-width fallback span. */
export const DAY_MS = 86_400_000;

/** `[min, max]` millis spanning every planned twin, or `null` when none have a
 *  schedule (the caller hides the whole control in that case). */
export function timelineRange(twins: PlannedTwin[]): [number, number] | null {
  let lo = Infinity;
  let hi = -Infinity;
  for (const t of twins) {
    if (!Number.isFinite(t.plannedStart)) continue;
    lo = Math.min(lo, t.plannedStart);
    hi = Math.max(hi, t.plannedStart);
    if (t.plannedEnd != null && Number.isFinite(t.plannedEnd)) hi = Math.max(hi, t.plannedEnd);
  }
  if (!Number.isFinite(lo)) return null;
  // A single instant would give a zero-width slider that cannot be dragged.
  return lo === hi ? [lo, lo + DAY_MS] : [lo, hi];
}

/** Where the Timeline stands: a date the user pinned (millis), `'all'` (Clear —
 *  nothing hidden), or `null` = follow today, the default while nothing is
 *  stored. Kept per project in localStorage as the millis or `'all'`. */
export type TimelinePin = number | 'all' | null;

/** A stored pin back from localStorage. Absent or unreadable = `null` (today). */
export function parseTimelinePin(raw: string | null): TimelinePin {
  if (raw === 'all') return 'all';
  if (raw == null || raw.trim() === '') return null; // Number('') is 0, not NaN
  const ms = Number(raw);
  return Number.isFinite(ms) ? ms : null;
}

/** The date the scene is filtered to, or `null` for Clear (show everything). */
export function timelineDate(pin: TimelinePin, todayMs: number): number | null {
  return pin === 'all' ? null : (pin ?? todayMs);
}

/** `YYYY-MM-DD` (UTC) — plan dates are days, not instants. */
export function fmtDay(ms: number): string {
  return new Date(ms).toISOString().slice(0, 10);
}

/** Twins not present at `dateMs` — hidden before `plannedStart`, and again from
 *  `plannedEnd` onwards when the twin has one (start inclusive, end exclusive).
 *  A twin with no `plannedEnd` is never re-hidden. Twins with no `plannedStart`
 *  never enter this list (the caller drops them before building it), so they are
 *  never hidden. */
export function hiddenAt(twins: PlannedTwin[], dateMs: number): string[] {
  const out: string[] = [];
  for (const t of twins) {
    if (dateMs < t.plannedStart || (t.plannedEnd != null && dateMs >= t.plannedEnd))
      out.push(t.twinId);
  }
  return out;
}
