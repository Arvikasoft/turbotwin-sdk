/**
 * Turbot's batch Snap to ground hand-off — `snap_to_ground`.
 *
 * Ground heights exist only in the user's browser (the open 3D viewer
 * raycasts its scene), so the agent never computes or writes a height. It
 * writes a `snap:` directive into the asker's chat session (the `render_view`
 * path, `viewerDirectiveTarget` / `sendViewerDirective`); the webclient hands
 * it to the 3D viewer, which asks the user to confirm, snaps every geo shape
 * of the named twins and writes each property through the user's own
 * connection. The tool then reads the twins' geo values back (with the
 * asker's rights, as the other project reads do) and reports only what it
 * read: it never claims a snap it did not see.
 */
import { tool } from '@langchain/core/tools';
import { z } from 'zod';
import { anyOf, readSnapshot, type SpacetimeConnections } from '@turbotwin/sdk';
import type { CallerConnectionResolver } from './reducer-helpers.js';
import { sendViewerDirective, viewerDirectiveTarget } from './render-tools.js';

/** Mirrors the web client's `SNAP_PREFIX` and `MAX_SNAP_TWINS`. */
const SNAP_PREFIX = 'snap:';
export const MAX_SNAP_TWINS = 50;

/** How long the read-back waits for the user to confirm and the viewer to
 *  write, how often it looks, and how long a quiet spell after the first
 *  change ends it early. */
const WAIT_MS = 60_000;
const POLL_MS = 2_000;
const SETTLE_MS = 6_000;

/**
 * Tool description, exported so the bench grades the shipped string (see
 * `RENDER_TOOL_DESCRIPTIONS`).
 */
export const SNAP_TOOL_DESCRIPTIONS = {
  snap_to_ground:
    'Snap the geospatial shapes (lines, areas, points) of one or more twins to the ground: every vertex keeps its ' +
    'position and gets the height of the ground under it in the 3D viewer. Use it to give heights to lines without ' +
    'elevation (e.g. before driving a line) or when the user asks to snap, drape or put shapes on the ground. ' +
    "Only works while the user has the project's 3D viewer open (the .../viewer3d route); if they are elsewhere, call " +
    'navigate_route to send them there first. Give twin ids (find them with search_twins or list_twins; at most 50); ' +
    'propertyName limits it to one property. The user confirms on their screen before anything is written, and ' +
    'chooses on screen what happens to points with no ground under them. Leave misses out unless the user said ' +
    'in this conversation how to treat such points; never choose for them. Report only what the result says was ' +
    'snapped.',
} as const;

/** A twin's geo property key in the read-back. */
const keyOf = (twinId: string, name: string) => `${twinId}\u0000${name}`;

interface GeoRowLike {
  twinId: string;
  name: string;
  value?: { tag?: string; value?: unknown } | null;
}

/** Every altitude of a geo value, in order (null where unset): its fingerprint
 *  for "did the heights change". Walks any shape: a position is an object
 *  with latitude and longitude. */
export function altitudesOf(value: unknown): (number | null)[] {
  const out: (number | null)[] = [];
  const walk = (v: unknown) => {
    if (Array.isArray(v)) return v.forEach(walk);
    if (!v || typeof v !== 'object') return;
    const o = v as Record<string, unknown>;
    if (typeof o.latitude === 'number' && typeof o.longitude === 'number') {
      out.push(typeof o.altitude === 'number' ? o.altitude : null);
      return;
    }
    Object.values(o).forEach(walk);
  };
  walk(value);
  return out;
}

/** The geo properties of `twinIds` (only `propertyName` when given), each
 *  with its altitude fingerprint. */
export function geoFingerprints(
  rows: Iterable<GeoRowLike>,
  twinIds: readonly string[],
  propertyName?: string | null,
): Map<string, string> {
  const ids = new Set(twinIds);
  const out = new Map<string, string>();
  for (const r of rows) {
    if (!ids.has(r.twinId) || r.value?.tag !== 'Geospatial') continue;
    if (propertyName && r.name !== propertyName) continue;
    out.set(keyOf(r.twinId, r.name), JSON.stringify(altitudesOf(r.value.value)));
  }
  return out;
}

/** The properties whose fingerprint differs from `before` (a property gone
 *  meanwhile does not count). */
export function changedKeys(before: Map<string, string>, after: Map<string, string>): string[] {
  return [...before.keys()].filter((k) => after.has(k) && after.get(k) !== before.get(k));
}

const label = (key: string) => {
  const [twinId, name] = key.split('\u0000');
  return `${twinId} ${name}`;
};

/** The tool's result text from what the read-back saw. */
export function snapResultText(before: Map<string, string>, changed: readonly string[]): string {
  const total = before.size;
  if (changed.length === 0) {
    return (
      `Sent the request to the user's 3D viewer, but none of the ${total} geospatial ${total === 1 ? 'property' : 'properties'} ` +
      'changed within a minute: the user may have cancelled, not confirmed yet, or there was no ground under them. ' +
      'Do NOT say the shapes were snapped; ask the user what they see.'
    );
  }
  const done = new Set(changed);
  const rest = [...before.keys()].filter((k) => !done.has(k));
  return (
    `Snapped to the ground (${changed.length} of ${total} geospatial ${total === 1 ? 'property' : 'properties'}): ` +
    changed.map(label).join(', ') +
    '.' +
    (rest.length
      ? ` Not changed: ${rest.map(label).join(', ')} (no ground under them, skipped, or still being written).`
      : '') +
    ' The user can undo each change from Edit History.'
  );
}

export interface SnapToolsOptions {
  /** The asker's project connections for the read-back (the plain read
   *  resolver). When absent, the static `connections` are read. */
  resolveReadConnections?: CallerConnectionResolver;
  /** Test hook: the read-back's clock. */
  sleep?: (ms: number) => Promise<void>;
}

export function createSnapTools(connections: SpacetimeConnections, options: SnapToolsOptions = {}) {
  const sleep = options.sleep ?? ((ms: number) => new Promise<void>((r) => setTimeout(r, ms)));

  /** The twins' geo rows, or null when the project cannot be read. */
  const readGeoRows = async (twinIds: string[]): Promise<Iterable<GeoRowLike> | null> => {
    try {
      const resolve = options.resolveReadConnections;
      const c = resolve ? await resolve() : connections;
      if (!c || typeof c === 'string') return null;
      const core = (c as SpacetimeConnections).core as unknown as { db?: Record<string, unknown> };
      const db = resolve ? (await readSnapshot(core, { complex_property: anyOf('twin_id', twinIds) })).db : core?.db;
      const table = db?.complex_property as { iter(): Iterable<GeoRowLike> } | undefined;
      return table ? [...table.iter()] : null;
    } catch {
      return null;
    }
  };

  const snapToGround = tool(
    async ({ twinIds, propertyName, misses }) => {
      const ids = [...new Set((twinIds ?? []).filter((id) => typeof id === 'string' && id))];
      if (!ids.length) return 'Give at least one twin id.';
      if (ids.length > MAX_SNAP_TWINS) {
        return `At most ${MAX_SNAP_TWINS} twins per call (${ids.length} given): snap them in smaller groups.`;
      }

      const rows = await readGeoRows(ids);
      const before = rows ? geoFingerprints(rows, ids, propertyName) : null;
      if (before && before.size === 0) {
        return propertyName
          ? `None of these twins has a geospatial value in "${propertyName}" to snap.`
          : 'None of these twins has a geospatial value (line, area or point) to snap.';
      }

      const target = await viewerDirectiveTarget(connections, 'a snap to the ground', 'snap_to_ground');
      if (typeof target === 'string') return target;
      const payload = { twinIds: ids, propertyName: propertyName || undefined, misses: misses || undefined };
      const rejected = await sendViewerDirective(
        connections.multiplayer,
        target,
        `${SNAP_PREFIX}${JSON.stringify(payload)}`,
      );
      if (rejected) return rejected;

      if (!before) {
        return (
          "Sent the snap request to the user's 3D viewer; they confirm it on their screen. " +
          "I could not read the twins' values to check the result, so do NOT say the shapes were snapped."
        );
      }

      // Read back until every property changed, the changes settle, or the wait ends.
      let changed: string[] = [];
      let lastChangeAt = 0;
      for (let waited = 0; waited < WAIT_MS; waited += POLL_MS) {
        await sleep(POLL_MS);
        const now = await readGeoRows(ids);
        if (!now) continue;
        const next = changedKeys(before, geoFingerprints(now, ids, propertyName));
        if (next.length !== changed.length) lastChangeAt = waited;
        changed = next;
        if (changed.length === before.size) break;
        if (changed.length && waited - lastChangeAt >= SETTLE_MS) break;
      }
      return snapResultText(before, changed);
    },
    {
      name: 'snap_to_ground',
      description: SNAP_TOOL_DESCRIPTIONS.snap_to_ground,
      schema: z.object({
        twinIds: z
          .array(z.string())
          .min(1)
          .max(MAX_SNAP_TWINS)
          .describe(`Ids of the twins whose geospatial shapes to snap (1 to ${MAX_SNAP_TWINS}).`),
        propertyName: z
          .string()
          .optional()
          .nullable()
          .describe('Only this geospatial property (e.g. "route"). Omit for every geospatial property of the twins.'),
        misses: z
          .enum(['ask', 'fill', 'keep'])
          .optional()
          .nullable()
          .describe(
            'Only when the user said how to treat points with no ground under them: "fill" blends heights from the ' +
              'snapped neighbours along the line, "keep" leaves them as they are (on the ground when they have no ' +
              'height). Omit it otherwise: the user is asked on screen.',
          ),
      }),
    },
  );

  return [snapToGround];
}
