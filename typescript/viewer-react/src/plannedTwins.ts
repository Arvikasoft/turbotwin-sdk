/**
 * Data layer for the viewer's development-schedule timeline: the project's
 * twins carrying DTDL `plannedStart` / `plannedEnd` dateTime properties.
 *
 * Its own module (not TimelinePanel.tsx) for the same two reasons as
 * trajectoryData.ts: react-refresh wants a component file to export only
 * components, and the page needs the count to decide whether to show the rail
 * button at all.
 */

import { useCallback, useEffect, useMemo, useState } from 'react';
import { useViewerHost } from './host';
import {
  hiddenAt,
  parseTimelinePin,
  timelineDate,
  type PlannedTwin,
  type TimelinePin,
} from './timelineHidden';

/**
 * The project's twins carrying a `plannedStart` dateTime property (plus
 * `plannedEnd` when present), reactive to core-table changes. Both feeding
 * tables are already subscribed on /viewer3d: `twin_property` in the `base`
 * group, `primitive_property_date_time` in `properties`.
 *
 * Direct twin properties only: a `plannedStart` under a component or a
 * relationship is skipped. The schedule is a property of the twin itself.
 */
export function usePlannedTwins(): PlannedTwin[] {
  const db = useViewerHost().coreConn?.db ?? null;
  const [tick, setTick] = useState(0);

  useEffect(() => {
    if (!db) return;
    // Coalesce bursts. `twin_property` runs ~90k rows on a large site and
    // the memo below is a full scan of it, so an import inserting thousands of
    // rows must not trigger one rescan per row.
    let pending: ReturnType<typeof setTimeout> | undefined;
    const bump = () => {
      clearTimeout(pending);
      pending = setTimeout(() => setTick((t) => t + 1), 250);
    };
    db.twin_property?.onInsert?.(bump);
    db.twin_property?.onDelete?.(bump);
    db.primitive_property_date_time?.onInsert?.(bump);
    db.primitive_property_date_time?.onUpdate?.(bump);
    db.primitive_property_date_time?.onDelete?.(bump);
    return () => {
      clearTimeout(pending);
      db.twin_property?.removeOnInsert?.(bump);
      db.twin_property?.removeOnDelete?.(bump);
      db.primitive_property_date_time?.removeOnInsert?.(bump);
      db.primitive_property_date_time?.removeOnUpdate?.(bump);
      db.primitive_property_date_time?.removeOnDelete?.(bump);
    };
  }, [db]);

  return useMemo(() => {
    if (!db?.twin_property) return [];
    const millisOf = new Map<bigint, number>();
    for (const row of db.primitive_property_date_time?.iter() ?? []) {
      millisOf.set(row.propertyId, Number(row.value.__timestamp_micros_since_unix_epoch__ / 1000n));
    }
    const byTwin = new Map<string, PlannedTwin>();
    for (const p of db.twin_property.iter()) {
      if (p.name !== 'plannedStart' && p.name !== 'plannedEnd') continue;
      if (p.componentInstanceId != null || p.relationshipInstanceId != null) continue;
      const ms = millisOf.get(p.propertyId);
      if (ms === undefined) continue;
      const cur = byTwin.get(p.twinId) ?? { twinId: p.twinId, plannedStart: NaN };
      if (p.name === 'plannedStart') cur.plannedStart = ms;
      else cur.plannedEnd = ms;
      byTwin.set(p.twinId, cur);
    }
    // plannedStart is what puts a twin on the timeline at all (it anchors both
    // the range and the window); a lone plannedEnd is dropped.
    return [...byTwin.values()].filter((t) => Number.isFinite(t.plannedStart));
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [db, tick]);
}

const TIMELINE_STORAGE_PREFIX = 'tt-timeline-date:';

const readPin = (key: string) => parseTimelinePin(localStorage.getItem(key));

export interface TimelineState {
  /** The plan date the scene is filtered to, or `null` = Clear (nothing hidden). */
  date: number | null;
  /** Nothing pinned: `date` is today. */
  followsToday: boolean;
  /** Twins not present at `date`. */
  hidden: string[];
  /** Pin a date, `'all'` to clear, or `null` to follow today again. */
  setPin: (pin: TimelinePin) => void;
}

/**
 * The Timeline's date, remembered per project per browser. With nothing stored
 * it follows today, so the viewer opens on the site as planned for now. A drag,
 * Play or Clear stores the choice; Today (`setPin(null)`) removes it.
 *
 * Lifted out of TimelinePanel so the rail button can show that twins are hidden
 * while the flyout is closed.
 *
 * "Today" is read once when the page loads: a tab left open past midnight
 * keeps the old day until a reload.
 */
export function useTimeline(twins: PlannedTwin[], scope: string): TimelineState {
  const key = TIMELINE_STORAGE_PREFIX + scope;
  const [today] = useState(Date.now);
  const [state, setState] = useState(() => ({ key, pin: readPin(key) }));
  // The page is not remounted on a project switch — re-read for the new one.
  if (state.key !== key) setState({ key, pin: readPin(key) });

  const setPin = useCallback(
    (pin: TimelinePin) => {
      if (pin == null) localStorage.removeItem(key);
      else localStorage.setItem(key, String(pin));
      setState({ key, pin });
    },
    [key],
  );

  const date = timelineDate(state.pin, today);
  const hidden = useMemo(() => (date == null ? [] : hiddenAt(twins, date)), [twins, date]);
  return { date, followsToday: state.pin == null, hidden, setPin };
}
