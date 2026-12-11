/**
 * Schema preflight.
 *
 * Detects, *before* the BSATN decoder crashes, that a deployed `{org}-org` module
 * has drifted from the client's compiled bindings on a per-table basis, so a
 * schema-mismatch warning can name the skewed tables instead of relying solely on
 * catching the decoder's `RangeError` afterwards.
 *
 * How it works (a runtime compare, no codegen change):
 *  - The client's compiled bindings carry, per table, a fully-*inlined*
 *    `rowSpacetimeType` (enums/Sum types expanded in place, no typespace Refs).
 *    Reached generically via the connection's internal `INTERNAL_REMOTE_MODULE`
 *    accessor (a non-exported Symbol, discovered on the prototype chain).
 *  - The live module's schema comes from `GET /v1/database/{db}/schema?version=10`
 *    (`RawModuleDefV10`, JWT-authed). It is *ref-based*: each table points at a
 *    `product_type_ref` into a `Typespace`, and product/sum elements may themselves
 *    be `Ref`s.
 *  - Both are normalized to the same **canonical structural string** (`canonicalize*`)
 *    that resolves Refs and **drops all names** — field *and* variant names — because
 *    the wire uses lowercase variant names (`inherit`/`auto`/`manual`) where the
 *    bindings use PascalCase (`Inherit`/`Auto`/`Manual`); keeping names would
 *    false-positive every enum. Order is preserved (BSATN layout is positional).
 *
 * Conservative by design (a client may be built before or after the module it reads):
 *  - A table whose canonicalization *throws* on either side is treated as
 *    **inconclusive** and never flagged — an unforeseen wire shape yields silence,
 *    not a false banner.
 *  - Only tables present in **both** bindings and live schema that **differ** are
 *    reported skewed. (Missing-from-live is left to the subscribe-retry path.)
 *  - This module is pure + side-effect-free; the caller decides what to do with the
 *    result. It never drops a skewed table from the subscription.
 *
 * For a matching table, canon(bindings inlined) === canon(wire ref-resolved), so a
 * compatible module never false-positives.
 */

import { fetchScoped, type ScopedTokenFn } from './scopedToken.js';

/* ----------------------------- Wire (RawModuleDefV10) types ----------------------------- */

/** A wire `AlgebraicType`: a single-key tagged union, e.g. `{ U32: [] }`, `{ Ref: 37 }`,
 *  `{ Product: { elements } }`, `{ Sum: { variants } }`, `{ Array: <type> }`. */
type WireType = Record<string, unknown>;
interface WireElement {
  name?: { some: string } | { none: [] };
  algebraic_type: WireType;
}
interface WireProduct {
  elements: WireElement[];
}
interface WireSum {
  variants: WireElement[];
}

/** Parsed `GET /schema?version=10` doc, reduced to what the preflight needs. */
export interface ParsedSchema {
  typespace: WireType[];
  /** `source_name` → `product_type_ref` (index into `typespace`). */
  tablesByRef: Map<string, number>;
}

/* ----------------------------- Bindings runtime types ----------------------------- */

/** The SDK runtime `AlgebraicType`: `{ tag, value }`. `rowSpacetimeType` is the bare
 *  `value` of a `Product` (i.e. `{ elements }`), so callers wrap it before canonicalizing. */
interface BindingsType {
  tag: string;
  value?: unknown;
}

const PRIMITIVE_TAGS = new Set([
  'Bool',
  'I8',
  'U8',
  'I16',
  'U16',
  'I32',
  'U32',
  'I64',
  'U64',
  'I128',
  'U128',
  'I256',
  'U256',
  'F32',
  'F64',
  'String',
]);
const MAX_DEPTH = 64;

/* --------------------------------- Canonicalizers --------------------------------- */

/** Canonicalize a wire `AlgebraicType` (resolving `Ref`s against `typespace`).
 *  Names are dropped; element/variant order is preserved. Throws on an unknown tag. */
export function canonicalizeWire(type: WireType, typespace: WireType[], depth = 0): string {
  if (depth > MAX_DEPTH) throw new Error('schemaPreflight: wire type too deep');
  const tag = Object.keys(type)[0];
  const val = type[tag];
  switch (tag) {
    case 'Ref':
      return canonicalizeWire(typespace[val as number], typespace, depth + 1);
    case 'Product':
      return (
        'P(' + (val as WireProduct).elements.map((e) => canonicalizeWire(e.algebraic_type, typespace, depth + 1)).join(',') + ')'
      );
    case 'Sum':
      return (
        'S(' + (val as WireSum).variants.map((v) => canonicalizeWire(v.algebraic_type, typespace, depth + 1)).join(',') + ')'
      );
    case 'Array': {
      // `ArrayType` serializes flattened to its element type; tolerate an `{elem_ty}` wrapper.
      const v = val as WireType & { elem_ty?: WireType };
      const elem =
        v && typeof v === 'object' && 'elem_ty' in v && !PRIMITIVE_TAGS.has(Object.keys(v)[0])
          ? (v.elem_ty as WireType)
          : (val as WireType);
      return 'A(' + canonicalizeWire(elem, typespace, depth + 1) + ')';
    }
    default:
      if (PRIMITIVE_TAGS.has(tag)) return tag;
      throw new Error('schemaPreflight: unknown wire tag ' + tag);
  }
}

/** Canonicalize a bindings runtime `AlgebraicType` (`{ tag, value }`). `rowSpacetimeType`
 *  is inlined (no Refs), but Refs are resolved defensively if a `typespace` is supplied.
 *  Produces the *same* string as {@link canonicalizeWire} for a structurally-equal type. */
export function canonicalizeBindings(type: BindingsType, typespace?: BindingsType[], depth = 0): string {
  if (depth > MAX_DEPTH) throw new Error('schemaPreflight: bindings type too deep');
  switch (type.tag) {
    case 'Ref': {
      if (!typespace) throw new Error('schemaPreflight: Ref in bindings type without typespace');
      return canonicalizeBindings(typespace[type.value as number], typespace, depth + 1);
    }
    case 'Product':
      return (
        'P(' +
        (type.value as { elements: { algebraicType: BindingsType }[] }).elements
          .map((e) => canonicalizeBindings(e.algebraicType, typespace, depth + 1))
          .join(',') +
        ')'
      );
    case 'Sum':
      return (
        'S(' +
        (type.value as { variants: { algebraicType: BindingsType }[] }).variants
          .map((v) => canonicalizeBindings(v.algebraicType, typespace, depth + 1))
          .join(',') +
        ')'
      );
    case 'Array':
      return 'A(' + canonicalizeBindings(type.value as BindingsType, typespace, depth + 1) + ')';
    default:
      if (PRIMITIVE_TAGS.has(type.tag)) return type.tag;
      throw new Error('schemaPreflight: unknown bindings tag ' + type.tag);
  }
}

/* --------------------------------- Schema fetch + parse --------------------------------- */

/** Resolve a view's ROW type ref from its `return_type`. Two shapes exist:
 *
 *  - multi-row view → `{ Array: { Ref: n } }`
 *  - **single-row view** → `Option<T>`, i.e. `{ Sum: { variants: [some→{Ref:n}, none→…] } }`
 *
 *  Handling only the first is a false-positive generator: `my_settings`, `my_app_status`
 *  and `my_account` are all `Option<T>` single-row views, so they were absent from the
 *  live map and reported `missing on server` on every connect — against a module that was
 *  perfectly in sync, three lines above a `subscriptions applied` success. That trains
 *  people to skim past this warning, which is the one place a REAL drift gets named.
 *
 *  The `some` variant's ref is the same product ref as the view's backing table
 *  (verified live: `my_settings` → Ref 29 === `mp_settings.product_type_ref`), so the
 *  skew comparison is identical to a table's. */
function viewRowTypeRef(returnType: unknown): number | undefined {
  const rt = returnType as { Array?: { Ref?: number }; Sum?: { variants?: WireElement[] } } | undefined;

  const arrayRef = rt?.Array?.Ref;
  if (typeof arrayRef === 'number') return arrayRef;

  const some = rt?.Sum?.variants?.find((v) => (v.name as { some?: string } | undefined)?.some === 'some');
  const someRef = (some?.algebraic_type as { Ref?: number } | undefined)?.Ref;
  return typeof someRef === 'number' ? someRef : undefined;
}

/** `RawModuleDefV10` arrives as `{ sections: [ {Typespace}, {Tables}, {Views}, ... ] }`.
 *  Reduce it to the typespace + `source_name → product_type_ref` map. Views are folded
 *  into the SAME map: a view's row type ref (see {@link viewRowTypeRef}) is the exact
 *  analogue of a table's `product_type_ref`, so presence + skew comparison works
 *  identically. Without this, every `my_*`/`org_*` view the bindings expect is absent
 *  from the live map and falsely reported "missing on server" — the views live in their
 *  own `Views` section, not `Tables`. */
export function parseSchemaV10(doc: unknown): ParsedSchema {
  const sections = (doc as { sections?: unknown[] })?.sections ?? (doc as unknown[]);
  const sec = (tag: string): unknown => {
    const s = (sections as Record<string, unknown>[]).find((x) => tag in x);
    return s ? (s as Record<string, unknown>)[tag] : undefined;
  };
  const typespace: WireType[] = (sec('Typespace') as { types?: WireType[] } | undefined)?.types ?? [];
  const tables: { source_name: string; product_type_ref: number }[] =
    (sec('Tables') as { source_name: string; product_type_ref: number }[] | undefined) ?? [];
  const tablesByRef = new Map<string, number>();
  for (const t of tables) tablesByRef.set(t.source_name, t.product_type_ref);
  // Views: key by source_name, ref = the view's row type (Array element, or the
  // `some` variant for an Option<T> single-row view).
  const views: { source_name: string; return_type?: unknown }[] = (sec('Views') as typeof views | undefined) ?? [];
  for (const v of views) {
    const ref = viewRowTypeRef(v.return_type);
    if (typeof ref === 'number') tablesByRef.set(v.source_name, ref);
  }
  return { typespace, tablesByRef };
}

/** Fetch the live module schema over authed HTTP (`/schema?version=10`, no WS needed).
 *  `getScopedToken` (optional) swaps the bearer for a minted `{db, scope:"read"}`
 *  token and re-mints + retries once on a 403. */
export async function fetchLiveSchema(
  serverUri: string,
  databaseName: string,
  token: string,
  getScopedToken?: ScopedTokenFn,
): Promise<unknown> {
  const res = await fetchScoped({ getScopedToken, fallbackToken: token, db: databaseName, scope: 'read' }, (t) =>
    fetch(`${serverUri}/v1/database/${databaseName}/schema?version=10`, { headers: { Authorization: `Bearer ${t ?? token}` } }),
  );
  if (!res.ok) throw new Error(`schema fetch failed (${res.status})`);
  return res.json();
}

/* --------------------------------- Bindings extraction --------------------------------- */

/** Discover the connection's non-exported `INTERNAL_REMOTE_MODULE` accessor (a `Symbol`
 *  on the `DbConnectionImpl` prototype chain) and return the `RemoteModule`, or `null`. */
function getRemoteModule(conn: unknown): { tables?: Record<string, unknown> } | null {
  if (!conn || typeof conn !== 'object') return null;
  let proto: object | null = Object.getPrototypeOf(conn);
  while (proto && proto !== Object.prototype) {
    const sym = Object.getOwnPropertySymbols(proto).find((s) => s.description === 'INTERNAL_REMOTE_MODULE');
    if (sym && typeof (conn as Record<symbol, unknown>)[sym] === 'function') {
      return (conn as Record<symbol, () => { tables?: Record<string, unknown> }>)[sym]();
    }
    proto = Object.getPrototypeOf(proto);
  }
  return null;
}

/** Canonicalize a `RemoteModule.tables` map (`sourceName → canonical structural string`).
 *
 *  Shared by the runtime preflight ({@link extractBindingsTypes}, which reaches the map
 *  off a live connection) AND the **build-time** schema-manifest emitter, which
 *  reaches the same map off `DbConnection.builder().remoteModule.tables`
 *  with no connection. Keeping a single implementation is load-bearing: the manifest's
 *  baked per-table hash is `sha256(<this canonical string>)`, and the runtime / pin-time
 *  seatbelt compares against it — they MUST be byte-identical, so there is exactly one
 *  canonicalizer for both sides to agree on.
 *
 *  Per-table failures are skipped (inconclusive), never thrown. */
export function canonicalizeRemoteModuleTables(tables: Record<string, unknown>): Map<string, string> {
  const out = new Map<string, string>();
  for (const tbl of Object.values(tables)) {
    const t = tbl as {
      sourceName?: string;
      tableName?: string;
      rowType?: unknown;
      rowSpacetimeType?: unknown;
    };
    // The LIVE `conn[INTERNAL_REMOTE_MODULE]()` table objects expose `sourceName`
    // (the SQL name — matches `/schema` `source_name`, so `comparePreflight` keys
    // line up) + `rowType` (the inlined `{ elements }` ProductType). The static
    // generated `DbConnection.builder().remoteModule` exposes the SAME pair; some
    // other shapes use `tableName`/`rowSpacetimeType`. Accept either.
    const name = t.sourceName ?? t.tableName;
    const rowType = t.rowType ?? t.rowSpacetimeType;
    if (!name || !rowType) continue;
    try {
      // The bare ProductType (`{ elements }`) — wrap as a Product node.
      out.set(name, canonicalizeBindings({ tag: 'Product', value: rowType }));
    } catch {
      // Unknown shape for this table → inconclusive, skip.
    }
  }
  return out;
}

/** Build `tableName → canonical structural string` from the connection's compiled bindings.
 *  Per-table failures are skipped (inconclusive), never thrown. Returns `null` if the
 *  bindings can't be reached at all. */
export function extractBindingsTypes(conn: unknown): Map<string, string> | null {
  const rm = getRemoteModule(conn);
  if (!rm?.tables) return null;
  return canonicalizeRemoteModuleTables(rm.tables);
}

/* --------------------------------- Compare + orchestrate --------------------------------- */

export interface PreflightResult {
  /** Tables present in both bindings and live schema whose structural layout differs. */
  skewedTables: string[];
  /** True when the preflight could not run (no bindings, fetch failed, etc.). */
  inconclusive: boolean;
}

/** Compare compiled-bindings canonical types against a parsed live schema.
 *  Only definite per-table differences are reported; canonicalize failures are skipped. */
export function comparePreflight(expectedByTable: Map<string, string>, live: ParsedSchema): string[] {
  const skewed: string[] = [];
  for (const [name, expected] of expectedByTable) {
    const ref = live.tablesByRef.get(name);
    if (ref === undefined) continue; // missing-from-live → handled by subscribe-retry, not flagged
    let liveCanon: string;
    try {
      liveCanon = canonicalizeWire(live.typespace[ref], live.typespace);
    } catch {
      continue; // unknown live shape → inconclusive
    }
    if (liveCanon !== expected) skewed.push(name);
  }
  return skewed;
}

/** Run the full org-module preflight. Fully guarded: any failure resolves to
 *  `{ skewedTables: [], inconclusive: true }` so the caller can safely fall back to the
 *  reactive `RangeError` catcher. */
export async function runOrgSchemaPreflight(
  conn: unknown,
  serverUri: string,
  databaseName: string,
  token: string | undefined,
  getScopedToken?: ScopedTokenFn,
): Promise<PreflightResult> {
  try {
    if (!token || !databaseName) return { skewedTables: [], inconclusive: true };
    const expected = extractBindingsTypes(conn);
    if (!expected || expected.size === 0) return { skewedTables: [], inconclusive: true };
    const doc = await fetchLiveSchema(serverUri, databaseName, token, getScopedToken);
    const live = parseSchemaV10(doc);
    if (live.tablesByRef.size === 0) return { skewedTables: [], inconclusive: true };
    return { skewedTables: comparePreflight(expected, live), inconclusive: false };
  } catch {
    return { skewedTables: [], inconclusive: true };
  }
}
