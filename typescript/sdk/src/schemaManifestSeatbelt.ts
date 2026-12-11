/**
 * Pin-against-manifest seatbelt.
 *
 * The schema preflight (`schemaPreflight.ts`) compares the LIVE module's `/schema`
 * against the client's OWN compiled bindings. That needs bindings that match the
 * module. A client built against an *older* module schema has none to compare, so it
 * carries the baked **schema manifest** (`./generated/schema-manifest.json`, emitted
 * with the generated bindings) and validates the deployed module against that.
 *
 * Lives in the SDK package so every client gets it. The ConnectionManager calls
 * verifyModuleAgainstManifest() on connect and warns when a module's bindings have
 * drifted (a missing/renamed table is what makes a subscription silently never
 * apply → a 30s "Connection timeout").
 *
 * The hashes are directly comparable BY CONSTRUCTION: the manifest's per-table hash is
 * `sha256(canonicalizeRemoteModuleTables(bindings))` and here we recompute
 * `sha256(canonicalizeWire(live /schema))` — and `canon(bindings) === canon(wire)` for a
 * structurally-equal table. Same canonicalizer, same sha256(utf8) → identical hex.
 *
 * Conservative, mirroring `schemaPreflight`: any fetch/parse failure → `inconclusive`; a
 * per-table canonicalize throw → that table is `inconclusive`, never silently "compatible"
 * and never a false "skewed".
 */
import { parseSchemaV10, canonicalizeWire, fetchLiveSchema, type ParsedSchema } from './schemaPreflight.js';

// The baked manifest, co-located in this package's generated bindings. The SDK build
// (`vp pack`) inlines it into dist, so every SDK consumer — web clients, agent
// runtimes, MCP — carries the same fingerprints.
import manifestJson from './generated/schema-manifest.json';

/** One module's baked schema fingerprint. */
export interface ManifestModuleEntry {
  /** `hash(sorted[(tableName, tableHash)])` — the per-module pin/version unit. */
  digest: string;
  /** `sourceName → sha256(canonical structural string)` — the per-table compat unit. */
  tables: Record<string, string>;
}

export interface SchemaManifest {
  canonicalizerVersion: number;
  modules: Record<string, ManifestModuleEntry>;
}

export const SCHEMA_MANIFEST: SchemaManifest = manifestJson as unknown as SchemaManifest;

/** The baked entry for a module key (`core`, `org`, `mp`, …), or `null` if absent. */
export function getManifestModule(moduleKey: string): ManifestModuleEntry | null {
  return SCHEMA_MANIFEST.modules?.[moduleKey] ?? null;
}

export interface ManifestSeatbeltResult {
  moduleKey: string;
  /** Baked per-module digest (the pin target). */
  expectedDigest: string | null;
  /** Digest recomputed from the live schema over the BAKED table set; `null` if it could
   *  not be formed (a baked table missing/inconclusive live), so digest equality is N/A. */
  liveDigest: string | null;
  digestMatches: boolean;
  /** Baked tables present live whose structural layout differs (the actionable unit). */
  skewedTables: string[];
  /** Baked tables absent from the live schema. */
  missingFromLive: string[];
  /** Baked tables whose live canonicalization threw (unknown wire shape). */
  inconclusiveTables: string[];
  /** True iff every baked table is present live and structurally identical. */
  compatible: boolean;
  /** True when the check could not run at all (no manifest entry, fetch failed, …). */
  inconclusive: boolean;
}

/** sha256 hex of a UTF-8 string — byte-identical to the Node `createHash('sha256')` the
 *  build-time emitter uses, so a baked hash and a live-recomputed hash compare directly. */
async function sha256Hex(s: string): Promise<string> {
  const buf = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(s));
  return Array.from(new Uint8Array(buf))
    .map((b) => b.toString(16).padStart(2, '0'))
    .join('');
}

/** Replicates the emitter's `moduleDigest`: hash the sorted `[name, hash]` pairs. */
async function moduleDigest(tableHashes: Record<string, string>): Promise<string> {
  const sorted = Object.keys(tableHashes)
    .sort()
    .map((name) => [name, tableHashes[name]]);
  return sha256Hex(JSON.stringify(sorted));
}

/** Compare a parsed live schema against a baked manifest entry. Pure (no I/O) — unit-test
 *  surface. Only the baked table set is examined (the tables the webclient decodes); a live
 *  superset of extra server-side tables is irrelevant to BSATN decode and ignored. */
export async function compareLiveAgainstManifest(
  live: ParsedSchema,
  expected: ManifestModuleEntry,
): Promise<Omit<ManifestSeatbeltResult, 'moduleKey' | 'inconclusive' | 'expectedDigest'>> {
  const skewedTables: string[] = [];
  const missingFromLive: string[] = [];
  const inconclusiveTables: string[] = [];
  const liveHashes: Record<string, string> = {};

  for (const [name, bakedHash] of Object.entries(expected.tables)) {
    const ref = live.tablesByRef.get(name);
    if (ref === undefined) {
      missingFromLive.push(name);
      continue;
    }
    let liveHash: string;
    try {
      liveHash = await sha256Hex(canonicalizeWire(live.typespace[ref], live.typespace));
    } catch {
      inconclusiveTables.push(name);
      continue;
    }
    liveHashes[name] = liveHash;
    if (liveHash !== bakedHash) skewedTables.push(name);
  }

  // A comparable live digest can only be formed when EVERY baked table contributed a hash.
  const allPresent = missingFromLive.length === 0 && inconclusiveTables.length === 0;
  const liveDigest = allPresent ? await moduleDigest(liveHashes) : null;
  const digestMatches = liveDigest !== null && liveDigest === expected.digest;
  const compatible = skewedTables.length === 0 && missingFromLive.length === 0 && inconclusiveTables.length === 0;

  return { liveDigest, digestMatches, skewedTables, missingFromLive, inconclusiveTables, compatible };
}

/** Fetch the live module schema and validate it against the baked manifest. Fully guarded:
 *  any failure resolves to `{ inconclusive: true, … }` so a caller never hangs or hard-fails
 *  on an unexpected shape — it can fall back to the reactive RangeError catcher exactly as
 *  the rolling-project preflight does. */
export async function verifyModuleAgainstManifest(
  serverUri: string,
  databaseName: string,
  token: string | undefined,
  moduleKey: string,
): Promise<ManifestSeatbeltResult> {
  const base: ManifestSeatbeltResult = {
    moduleKey,
    expectedDigest: null,
    liveDigest: null,
    digestMatches: false,
    skewedTables: [],
    missingFromLive: [],
    inconclusiveTables: [],
    compatible: false,
    inconclusive: true,
  };
  try {
    if (!token || !databaseName) return base;
    const expected = getManifestModule(moduleKey);
    if (!expected || Object.keys(expected.tables).length === 0) return base;
    const doc = await fetchLiveSchema(serverUri, databaseName, token);
    const live = parseSchemaV10(doc);
    if (live.tablesByRef.size === 0) return base;
    const cmp = await compareLiveAgainstManifest(live, expected);
    return { ...base, ...cmp, expectedDigest: expected.digest, inconclusive: false };
  } catch {
    return base;
  }
}
