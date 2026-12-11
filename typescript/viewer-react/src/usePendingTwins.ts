/**
 * Draft-twin staging shared by every drop target (the 3D viewer, the map).
 *
 * A dropped model becomes a *draft* (no DB write) that `PendingTwinsPanel`
 * lists; Confirm persists it, with `add_twin_complete` when the draft has a
 * position (twin plus a Static metadata row in one transaction) or `add_twin`
 * without one. The host only says how to follow a draft on screen (`onFocus`)
 * and how to report results (`notify`); spread `panelProps` onto the panel.
 */
import { useCallback, useRef, useState } from 'react';
import type { DbConnection as CoreDbConnection } from '@turbotwin/sdk/src/generated/core';
import type { PendingTwin } from './panels/PendingTwinsPanel';

export type PendingTwinAt = { lat: number; lon: number; elev: number };
type Notify = (t: { message: string; severity: 'success' | 'error' }) => void;

/**
 * Derive a unique, filesystem-safe twinId from a model display name, avoiding
 * collisions with any existing twin id. `Pump` → `Pump`, then `Pump-2`, …
 */
function uniqueTwinId(baseName: string, existing: Set<string>): string {
  const base = baseName.replace(/[^A-Za-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '') || 'Twin';
  if (!existing.has(base)) return base;
  for (let n = 2; ; n++) {
    const candidate = `${base}-${n}`;
    if (!existing.has(candidate)) return candidate;
  }
}

export interface UsePendingTwinsOptions {
  coreConn: CoreDbConnection | null | undefined;
  notify: Notify;
  /** Bring something into view: a draft's localId, the id of a twin a Confirm
   *  just created, or `null` when the last draft was discarded. */
  onFocus?: (id: string | null) => void;
}

export function usePendingTwins({ coreConn, notify, onFocus }: UsePendingTwinsOptions) {
  const [pending, setPending] = useState<PendingTwin[]>([]);
  const [busyIds, setBusyIds] = useState<Set<string>>(new Set());
  // The draft currently in view (panel highlight).
  const [activeLocalId, setActiveLocalId] = useState<string | null>(null);
  const localIdRef = useRef(0);
  const db = coreConn?.db;

  /** Stage a draft for a model; returns its localId (`draft-N`). The id is
   *  unique against existing twins and other drafts, read in the updater so
   *  a caller that awaited something first (the map's height sample) still
   *  sees the drafts staged meanwhile. */
  const stage = useCallback(
    (dtmi: string, name: string, at?: PendingTwinAt): string => {
      const localId = `draft-${localIdRef.current++}`;
      setPending((prev) => {
        const taken = new Set<string>(prev.map((p) => p.twinId));
        if (db?.digital_twin) {
          for (const twin of db.digital_twin.iter()) taken.add(twin.twinId);
        }
        const twinId = uniqueTwinId(name, taken);
        return [...prev, { localId, dtmi, name, twinId, ...(at && { at }) }];
      });
      setActiveLocalId(localId);
      return localId;
    },
    [db],
  );

  /** Write a resolved position onto a draft (drop-to-place). */
  const setAt = useCallback((localId: string, at: PendingTwinAt) => {
    setPending((prev) => prev.map((p) => (p.localId === localId ? { ...p, at } : p)));
  }, []);

  const changeId = useCallback((localId: string, twinId: string) => {
    setPending((prev) => prev.map((p) => (p.localId === localId ? { ...p, twinId } : p)));
  }, []);

  const focus = useCallback(
    (localId: string) => {
      onFocus?.(localId);
      setActiveLocalId(localId);
    },
    [onFocus],
  );

  // Discard a draft, then move to the next one (cycling), or report none left.
  const discard = useCallback(
    (localId: string) => {
      const idx = pending.findIndex((p) => p.localId === localId);
      const next = pending.filter((p) => p.localId !== localId);
      setPending(next);
      if (next.length > 0) {
        const target = next[Math.min(idx, next.length - 1)];
        onFocus?.(target.localId);
        setActiveLocalId(target.localId);
      } else {
        onFocus?.(null);
        setActiveLocalId(null);
      }
    },
    [pending, onFocus],
  );

  const discardAll = useCallback(() => {
    setPending([]);
    onFocus?.(null);
    setActiveLocalId(null);
  }, [onFocus]);

  // Confirm a draft: the actual persistence. An explicit `at` (a live ground
  // click) wins over the position the draft was dropped at.
  const confirm = useCallback(
    async (localId: string, at?: PendingTwinAt): Promise<boolean> => {
      const item = pending.find((p) => p.localId === localId);
      if (!item) return false;
      const placeAt = at ?? item.at;
      const twinId = item.twinId.trim();
      if (!twinId) {
        notify({ message: 'Twin ID is required.', severity: 'error' });
        return false;
      }
      if (!coreConn) {
        notify({ message: 'Not connected — cannot create twin.', severity: 'error' });
        return false;
      }
      if (db?.digital_twin) {
        for (const twin of db.digital_twin.iter()) {
          if (twin.twinId === twinId) {
            notify({ message: `Twin "${twinId}" already exists.`, severity: 'error' });
            return false;
          }
        }
      }

      setBusyIds((prev) => new Set(prev).add(localId));
      try {
        if (placeAt) {
          await coreConn.reducers.addTwinComplete({
            twinData: {
              twin: { twinId, dtmi: item.dtmi },
              metadata: {
                locationMode: { tag: 'Static' },
                geoLocationLatitude: placeAt.lat,
                geoLocationLongitude: placeAt.lon,
                geoLocationElevation: placeAt.elev,
                orientationYaw: undefined,
                orientationPitch: undefined,
                orientationRoll: undefined,
                streamName: undefined,
              },
              visualAsset: undefined,
              ueClass: undefined,
              components: [],
              properties: [],
              relationships: [],
              telemetryLinks: [],
            },
          });
        } else {
          await coreConn.reducers.addTwin({ twinData: { twinId, dtmi: item.dtmi } });
        }
        setPending((prev) => prev.filter((p) => p.localId !== localId));
        onFocus?.(twinId);
        setActiveLocalId(null);
        notify({
          message: placeAt
            ? `Placed twin "${twinId}" at ${placeAt.lat.toFixed(6)}, ${placeAt.lon.toFixed(6)}.`
            : `Created twin "${twinId}".`,
          severity: 'success',
        });
        return true;
      } catch (err) {
        notify({
          message: err instanceof Error ? err.message : 'Failed to create twin',
          severity: 'error',
        });
        return false;
      } finally {
        setBusyIds((prev) => {
          const next = new Set(prev);
          next.delete(localId);
          return next;
        });
      }
    },
    [pending, coreConn, db, notify, onFocus],
  );

  const confirmAll = useCallback(async () => {
    for (const { localId } of pending) {
      // Sequential so each addTwin sees the prior one's committed id.
      await confirm(localId);
    }
  }, [pending, confirm]);

  return {
    pending,
    activeLocalId,
    stage,
    setAt,
    focus,
    confirm,
    panelProps: {
      pending,
      busyIds,
      activeLocalId,
      onFocus: focus,
      onChangeId: changeId,
      onConfirm: confirm,
      onDiscard: discard,
      onConfirmAll: confirmAll,
      onDiscardAll: discardAll,
    },
  };
}

/** What `ViewerPage` needs from a host-owned draft list (its `pendingTwins`
 *  prop): a `usePendingTwins` result the host shares with other drop targets. */
export type PendingTwinsController = Pick<
  ReturnType<typeof usePendingTwins>,
  'pending' | 'activeLocalId' | 'stage' | 'setAt' | 'focus' | 'confirm'
>;
