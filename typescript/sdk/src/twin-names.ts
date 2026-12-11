// Mirrors the Unreal implementation
// (`USTDBFunctionLibrary::GetDisplayNamePropertyCandidates`); contract doc:
// docs/public/api-reference/system.md § Reserved keys.
/**
 * Twin display-name resolution.
 *
 * One rule, shared by every TypeScript consumer (webclient, agent-sdk,
 * mcp-server, customer apps): a twin's human-readable label is the value of
 * the first non-empty string property among the candidates
 *
 *   1. the property named by `system_config["display_name_property"]` (if set)
 *   2. "displayName"
 *   3. "name"
 *
 * falling back to the twin id when none resolves. The Unreal plugin applies
 * the same rule. The reserved key is described under "Reserved keys" in the
 * System reference of the TurboTwin documentation.
 *
 * All lookups are `iter()` scans over the client cache on purpose: index
 * accessor naming differs across generated-binding generations (camelCase vs
 * snake aliases), while `iter()` is universal. `buildTwinDisplayNameMap` is
 * the bulk path (one scan of each table, O(properties)); callers rendering
 * many twins build the map once per data change and do O(1) `get`s, never
 * per-row resolution.
 */

/** The reserved `system_config` key naming the display-name property. */
export const DISPLAY_NAME_PROPERTY_KEY = 'display_name_property';

interface SystemConfigRowLike {
  configKey: string;
  configValue: string;
}

interface TwinPropertyRowLike {
  twinId: string;
  name: string;
  propertyId: { toString(): string } | bigint | string;
}

interface StringPropertyRowLike {
  propertyId: { toString(): string } | bigint | string;
  value: string;
}

/** Structural db shape — every table optional so deploy skew (a core module
 *  or subscription missing a table) degrades to the twin-id fallback instead
 *  of throwing. */
export interface TwinNamesDbLike {
  system_config?: { iter(): Iterable<SystemConfigRowLike> };
  twin_property?: { iter(): Iterable<TwinPropertyRowLike> };
  primitive_property_string?: { iter(): Iterable<StringPropertyRowLike> };
}

/**
 * Property names that may hold a twin's display name, in priority order.
 * Always non-empty; without config it is `['displayName', 'name']`.
 */
export function displayNameCandidates(db: TwinNamesDbLike): string[] {
  const candidates: string[] = [];
  for (const row of db.system_config?.iter() ?? []) {
    if (row.configKey === DISPLAY_NAME_PROPERTY_KEY) {
      const configured = row.configValue.trim();
      if (configured) candidates.push(configured);
      break;
    }
  }
  for (const fallback of ['displayName', 'name']) {
    if (!candidates.includes(fallback)) candidates.push(fallback);
  }
  return candidates;
}

/**
 * Display names for every twin that has one, from a single scan of
 * `twin_property` and `primitive_property_string`. Twins with no resolvable
 * name are absent — callers do `map.get(id) ?? id`.
 */
export function buildTwinDisplayNameMap(db: TwinNamesDbLike): Map<string, string> {
  const candidates = displayNameCandidates(db);

  // propertyId -> owning twin + candidate priority, for candidate-named props only.
  const wanted = new Map<string, { twinId: string; rank: number }>();
  for (const p of db.twin_property?.iter() ?? []) {
    const rank = candidates.indexOf(p.name);
    if (rank !== -1) wanted.set(String(p.propertyId), { twinId: p.twinId, rank });
  }

  const out = new Map<string, string>();
  if (wanted.size === 0) return out;

  const bestRank = new Map<string, number>();
  for (const s of db.primitive_property_string?.iter() ?? []) {
    const w = wanted.get(String(s.propertyId));
    if (!w || !s.value) continue;
    const current = bestRank.get(w.twinId);
    if (current === undefined || w.rank < current) {
      bestRank.set(w.twinId, w.rank);
      out.set(w.twinId, s.value);
    }
  }
  return out;
}

/**
 * Display name for one twin, or the twin id when none resolves. For loops
 * over many twins use `buildTwinDisplayNameMap` instead.
 */
export function resolveTwinDisplayName(db: TwinNamesDbLike, twinId: string): string {
  const candidates = displayNameCandidates(db);

  const rankByPropId = new Map<string, number>();
  for (const p of db.twin_property?.iter() ?? []) {
    if (p.twinId !== twinId) continue;
    const rank = candidates.indexOf(p.name);
    if (rank !== -1) rankByPropId.set(String(p.propertyId), rank);
  }
  if (rankByPropId.size === 0) return twinId;

  let best: { rank: number; value: string } | undefined;
  for (const s of db.primitive_property_string?.iter() ?? []) {
    const rank = rankByPropId.get(String(s.propertyId));
    if (rank === undefined || !s.value) continue;
    if (!best || rank < best.rank) best = { rank, value: s.value };
  }
  return best?.value ?? twinId;
}
