import type { PendingTwin } from './panels/PendingTwinsPanel';
import type { PendingTwinPoint } from './protocol';

/** The drafts that have a position, in the viewer's `pendingTwins` `at` units. */
export function pendingTwinPoints(pending: readonly PendingTwin[]): PendingTwinPoint[] {
  return pending.flatMap(({ localId, at }) =>
    at
      ? [
          {
            id: localId,
            latE7: Math.round(at.lat * 1e7),
            lonE7: Math.round(at.lon * 1e7),
            elevMilli: Math.round(at.elev * 1000),
          },
        ]
      : [],
  );
}
