/**
 * Shared data layer for the 3D temporal features (trajectory trails + replay).
 *
 * Resolves the project's Dynamic twins + their `twin_transform` stream (like the
 * map page) and assigns each a stable palette colour, for the trail/replay UI
 * lists. The temporal queries themselves now run inside the viewer (bevy), not
 * here — this module only lists twins.
 */

import { useEffect, useMemo, useState } from 'react';
import { useViewerHost } from './host';

/** Trail colours — warm/high-contrast so they read against the blue Earth and
 *  black space (NOT blue). Assigned per stream in list order. */
export const PALETTE: [number, number, number][] = [
  [255, 165, 50], // amber
  [255, 80, 200], // magenta
  [170, 255, 70], // lime
  [255, 215, 60], // gold
  [245, 245, 255], // white
  [255, 95, 85], // coral
  [190, 120, 255], // violet
  [80, 255, 160], // spring green
];

export interface MovingTwin {
  twinId: string;
  streamName: string;
  color: [number, number, number];
}

/** The project's Dynamic twins that have a resolvable `twin_transform` stream,
 *  each assigned a stable palette colour. Reactive to core-table changes. */
export function useDynamicTwins(): MovingTwin[] {
  const db = useViewerHost().coreConn?.db ?? null;
  const [tick, setTick] = useState(0);

  useEffect(() => {
    if (!db) return;
    const bump = () => setTick((t) => t + 1);
    db.digital_twin?.onInsert?.(bump);
    db.digital_twin?.onDelete?.(bump);
    db.turbotwin_metadata?.onInsert?.(bump);
    db.turbotwin_metadata?.onUpdate?.(bump);
    db.twin_telemetry_link?.onInsert?.(bump);
    db.twin_telemetry_link?.onDelete?.(bump);
    return () => {
      db.digital_twin?.removeOnInsert?.(bump);
      db.digital_twin?.removeOnDelete?.(bump);
      db.turbotwin_metadata?.removeOnInsert?.(bump);
      db.turbotwin_metadata?.removeOnUpdate?.(bump);
      db.twin_telemetry_link?.removeOnInsert?.(bump);
      db.twin_telemetry_link?.removeOnDelete?.(bump);
    };
  }, [db]);

  return useMemo(() => {
    if (!db?.digital_twin) return [];
    const meta = new Map<string, { streamName?: string; mode: string }>();
    for (const m of db.turbotwin_metadata?.iter() ?? []) {
      meta.set(m.twinId, {
        streamName: m.streamName ?? undefined,
        mode: m.locationMode?.tag ?? 'None',
      });
    }
    const linkStream = new Map<string, string>();
    for (const l of db.twin_telemetry_link?.iter() ?? []) {
      if (l.telemetryName === 'location') linkStream.set(l.twinId, l.streamName);
    }
    const out: MovingTwin[] = [];
    for (const twin of db.digital_twin.iter()) {
      const m = meta.get(twin.twinId);
      if (m?.mode !== 'Dynamic') continue;
      const streamName = m.streamName ?? linkStream.get(twin.twinId);
      if (!streamName) continue;
      out.push({ twinId: twin.twinId, streamName, color: [0, 0, 0] });
    }
    out.sort((a, b) => a.twinId.localeCompare(b.twinId));
    out.forEach((t, i) => {
      t.color = PALETTE[i % PALETTE.length];
    });
    return out;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [db, tick]);
}
