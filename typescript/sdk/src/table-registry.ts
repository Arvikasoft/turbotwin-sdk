/**
 * Table Registry - Generic tools for querying SpacetimeDB tables
 *
 * Pure TypeScript class with no LangGraph dependencies.
 * Consumers wrap this in their own tool framework.
 */

import {
  type SpacetimeConnections,
  ALL_MODULE_NAMES,
  type AllModuleName,
  isEnumType,
  isTimestamp,
  serializeForJson,
} from './types.js';

/**
 * What a filter value is compared with, exactly and ignoring case, when the row's value is not a
 * string: the value as query_table prints it (an enum by its tag, an Identity in decimal) and its
 * own String() (an Identity's hex). String(enum) is "[object Object]", which no filter ever matched.
 */
function filterTexts(value: unknown): string[] {
  const printed = serializeForJson(value);
  return [isEnumType(printed) ? printed.tag : String(printed), String(value)];
}

/** What a value sorts by: a Timestamp has no toString or valueOf, so its micros stand in for it. */
const sortKey = (value: unknown): unknown => (isTimestamp(value) ? value.__timestamp_micros_since_unix_epoch__ : value);

/**
 * Table metadata for known tables (provides descriptions and index hints)
 */
export interface TableMetadata {
  description: string;
  primaryKey: string | null;
  indexes: string[];
}

export interface DiscoveredTable {
  name: string;
  module: AllModuleName;
  rowCount: number;
  fields: string[];
}

export interface TableInfo extends DiscoveredTable {
  description: string;
  primaryKey: string | null;
  indexes: string[];
}

export interface QueryResult {
  table: string;
  module: AllModuleName;
  filter: { field: string; value: unknown } | null;
  filters?: Array<{ field: string; value: unknown }>;
  totalCount: number;
  returnedCount: number;
  offset?: number;
  fields: string[];
  /** Field names in the filters or `fields` that no row has: a filter on one matches nothing, `fields` leaves it out. */
  unknownFields?: string[];
  rows: unknown[];
}

export interface SearchResult {
  table: string;
  module: AllModuleName;
  matchCount: number;
  sample: unknown[];
}

// Metadata for well-known tables
export const TABLE_METADATA: Record<string, TableMetadata> = {
  // Core module (snake_case accessor names from SpacetimeDB SDK v2.0.1)
  digital_twin: {
    description: 'Digital twins - the main entities in the system',
    primaryKey: 'twinId',
    indexes: ['twinId', 'dtmi'],
  },
  twin_property: {
    description: 'Properties attached to twins (key-value pairs)',
    primaryKey: 'propertyId',
    indexes: ['twinId', 'propertyName', 'propertyId'],
  },
  twin_relationship_instance: {
    description: 'Relationships between twins',
    primaryKey: 'relationshipId',
    indexes: ['sourceTwinId', 'targetTwinId', 'relationshipName'],
  },
  dtdl_interface: { description: 'DTDL model definitions (interfaces)', primaryKey: 'dtmi', indexes: ['dtmi', 'displayName'] },
  dtdl_property: { description: 'Property definitions from DTDL models', primaryKey: null, indexes: ['dtmi', 'name'] },
  dtdl_relationship: { description: 'Relationship definitions from DTDL models', primaryKey: null, indexes: ['dtmi', 'name'] },
  dtdl_telemetry: { description: 'Telemetry definitions from DTDL models', primaryKey: null, indexes: ['dtmi', 'name'] },
  twin_telemetry_link: {
    description: 'Links between twins and telemetry streams',
    primaryKey: 'linkId',
    indexes: ['twinId', 'streamName'],
  },
  module_user: { description: 'User accounts and roles', primaryKey: 'identity', indexes: ['identity', 'username'] },
  // Telemetry module
  primitive_telemetry_double: {
    description: 'Double-precision float telemetry readings',
    primaryKey: null,
    indexes: ['streamId', 'streamName'],
  },
  primitive_telemetry_float: {
    description: 'Single-precision float telemetry readings',
    primaryKey: null,
    indexes: ['streamId', 'streamName'],
  },
  primitive_telemetry_integer: {
    description: 'Integer telemetry readings (i32)',
    primaryKey: null,
    indexes: ['streamId', 'streamName'],
  },
  primitive_telemetry_long: {
    description: 'Long integer telemetry readings (i64)',
    primaryKey: null,
    indexes: ['streamId', 'streamName'],
  },
  primitive_telemetry_string: { description: 'String telemetry readings', primaryKey: null, indexes: ['streamId', 'streamName'] },
  primitive_telemetry_bool: { description: 'Boolean telemetry readings', primaryKey: null, indexes: ['streamId', 'streamName'] },
  primitive_telemetry_bytes: { description: 'Binary telemetry readings', primaryKey: null, indexes: ['streamId', 'streamName'] },
  twin_transform: { description: 'Twin location/rotation transforms', primaryKey: 'streamId', indexes: ['streamId', 'twinId'] },
  complex_telemetry: {
    description: 'Complex/structured telemetry readings',
    primaryKey: null,
    indexes: ['streamId', 'streamName'],
  },
  // Multiplayer module (presence_state is public, session is private via discoverable_sessions view)
  presence_state: {
    description: 'Online presence of users/agents (org-wide)',
    primaryKey: 'presenceId',
    indexes: ['presenceId', 'displayName'],
  },
  discoverable_sessions: {
    description: 'Sessions visible to current user (open + participant)',
    primaryKey: 'sessionId',
    indexes: ['sessionId'],
  },
  player_focus: {
    description: 'What twin each player is focused on',
    primaryKey: 'presenceId',
    indexes: ['presenceId', 'focusedTwinId'],
  },
  web_cursor_state: {
    description: 'Webclient cursor positions (web-only, via my_web_cursor_states)',
    primaryKey: 'presenceId',
    indexes: ['presenceId'],
  },
  highlight_state: {
    description: 'Highlighted elements in the UI',
    primaryKey: 'highlightId',
    indexes: ['highlightId', 'twinId'],
  },
  annotation: { description: 'Annotations on twins', primaryKey: 'annotationId', indexes: ['annotationId', 'twinId'] },
  // Chat (session-scoped — chat_message is private, accessed via my_chat_messages view)
  my_chat_messages: {
    description: 'Chat messages visible to the current user (view)',
    primaryKey: 'messageId',
    indexes: ['messageId', 'sessionId'],
  },
};

/**
 * Table priority for search result ranking.
 * Lower number = higher priority (shown first).
 * Primary data tables that users typically ask about rank highest.
 */
const PRIORITY_PRIMARY = 1;
const PRIORITY_SECONDARY = 2;
const PRIORITY_METADATA = 3;
const PRIORITY_DEFAULT = 4;

const TABLE_PRIORITY: Record<string, number> = {
  // Primary: actual data the user cares about
  digital_twin: PRIORITY_PRIMARY,
  twin_property: PRIORITY_PRIMARY,
  twin_relationship_instance: PRIORITY_PRIMARY,
  telemetry_stream: PRIORITY_PRIMARY,
  twin_telemetry_link: PRIORITY_PRIMARY,
  presence_state: PRIORITY_PRIMARY,
  // Secondary: useful context
  dtdl_interface: PRIORITY_SECONDARY,
  primitive_telemetry_double: PRIORITY_SECONDARY,
  primitive_telemetry_float: PRIORITY_SECONDARY,
  primitive_telemetry_integer: PRIORITY_SECONDARY,
  primitive_telemetry_string: PRIORITY_SECONDARY,
  my_chat_messages: PRIORITY_SECONDARY,
  // Metadata: internal structure, rarely what the user wants
  dtdl_extends: PRIORITY_METADATA,
  dtdl_inheritance_chain: PRIORITY_METADATA,
  dtdl_property: PRIORITY_METADATA,
  dtdl_relationship: PRIORITY_METADATA,
  dtdl_telemetry: PRIORITY_METADATA,
  module_user: PRIORITY_METADATA,
};

/**
 * Key identifying fields per table for sample projection.
 * Only these fields are included in search result samples to avoid
 * returning massive nested objects (e.g., full DTDL model definitions).
 */
const SAMPLE_FIELDS: Record<string, string[]> = {
  digital_twin: ['twinId', 'dtmi', 'createdDateTime'],
  twin_property: ['twinId', 'name', 'propertyId'],
  twin_relationship_instance: ['sourceTwinId', 'targetTwinId', 'name'],
  dtdl_interface: ['dtmi', 'displayName', 'context'],
  dtdl_property: ['parentDtmi', 'name'],
  dtdl_relationship: ['parentDtmi', 'name', 'target'],
  dtdl_telemetry: ['parentDtmi', 'name'],
  dtdl_extends: ['childDtmi', 'parentDtmi'],
  dtdl_inheritance_chain: ['childDtmi', 'ancestorDtmi', 'depth'],
  twin_telemetry_link: ['twinId', 'streamName', 'linkId'],
  telemetry_stream: ['streamId', 'streamName', 'twinId'],
  presence_state: ['presenceId', 'displayName', 'projectId', 'isConnected'],
  player_focus: ['presenceId', 'focusedTwinId', 'currentTab'],
  my_chat_messages: ['messageId', 'sessionId', 'content'],
};

/** Max characters for any single string field in a projected sample */
const SAMPLE_FIELD_MAX_LENGTH = 200;

/**
 * Project a row to only key identifying fields for search result samples.
 * Falls back to first few fields if no projection is defined for the table.
 */
function projectSampleRow(row: Record<string, unknown>, tableName: string): unknown {
  const fields = SAMPLE_FIELDS[tableName];
  const projected: Record<string, unknown> = {};

  // BigInt-safe JSON.stringify replacer
  const safeStringify = (v: unknown): string => JSON.stringify(v, (_k, val) => (typeof val === 'bigint' ? val.toString() : val));

  const projectField = (v: unknown): unknown => {
    if (typeof v === 'string') {
      return v.length > SAMPLE_FIELD_MAX_LENGTH ? v.slice(0, SAMPLE_FIELD_MAX_LENGTH) + '...' : v;
    } else if (typeof v === 'bigint') {
      return v.toString();
    } else if (typeof v === 'object' && v !== null) {
      const s = safeStringify(v);
      return s.length > SAMPLE_FIELD_MAX_LENGTH ? s.slice(0, SAMPLE_FIELD_MAX_LENGTH) + '...' : v;
    }
    return v;
  };

  if (fields) {
    for (const f of fields) {
      if (row[f] !== undefined) {
        projected[f] = projectField(row[f]);
      }
    }
  } else {
    // Fallback: take first 4 fields, truncate values
    const keys = Object.keys(row).slice(0, 4);
    for (const k of keys) {
      projected[k] = projectField(row[k]);
    }
  }

  return projected;
}

/**
 * `searchTables`' answer from its per-table matches (in discovery order):
 * primary data tables first, metadata tables last, then by match count; the
 * first `limit` tables. Exported for a caller that searches one table at a time.
 */
export function rankSearchResults(
  query: string,
  results: SearchResult[],
  limit: number,
): { query: string; totalMatches: number; tableMatches: SearchResult[] } {
  const ranked = [...results].sort((a, b) => {
    const pa = TABLE_PRIORITY[a.table] ?? PRIORITY_DEFAULT;
    const pb = TABLE_PRIORITY[b.table] ?? PRIORITY_DEFAULT;
    if (pa !== pb) return pa - pb;
    return b.matchCount - a.matchCount;
  });
  return {
    query,
    totalMatches: ranked.reduce((sum, r) => sum + r.matchCount, 0),
    tableMatches: ranked.slice(0, limit),
  };
}

/**
 * Get the list of connected module names from a connections object
 */
function getConnectedModuleNames(connections: SpacetimeConnections): AllModuleName[] {
  const connected: AllModuleName[] = [];
  for (const name of ALL_MODULE_NAMES) {
    if ((connections as any)[name]) {
      connected.push(name);
    }
  }
  return connected;
}

/**
 * Get the db accessor for a module
 */
function getModuleDb(connections: SpacetimeConnections, module: AllModuleName): unknown {
  return (connections as any)[module]?.db;
}

/**
 * Discover all available tables from the connection's db objects.
 * Uses iterator peek for field names and incremental counting to avoid
 * materializing every row into an array.
 */
export function discoverTables(connections: SpacetimeConnections): DiscoveredTable[] {
  const discovered: DiscoveredTable[] = [];

  for (const moduleName of getConnectedModuleNames(connections)) {
    const db = getModuleDb(connections, moduleName) as Record<string, unknown> | undefined;
    if (!db) continue;

    // Regenerated bindings expose every table TWICE: the camelCase accessor plus a
    // deprecated snake_case alias getter that resolves to the SAME table handle
    // (`__withTableAccessorAliases`). Both are enumerable, so a raw Object.keys walk
    // reported (and iterated) each table twice. Dedupe by handle identity and keep the
    // snake_case server source name — that is what TABLE_METADATA is keyed on.
    const seenHandles = new Map<unknown, number>();

    for (const key of Object.keys(db)) {
      if (hidden(key)) continue;
      try {
        const table = db[key] as { iter?: () => Iterable<unknown>; count?: () => number | bigint } | undefined;
        if (typeof table?.iter !== 'function') continue;

        const dupeIndex = seenHandles.get(table);
        if (dupeIndex !== undefined) {
          const prev = discovered[dupeIndex];
          if (prev && !/[A-Z]/.test(key)) prev.name = key;
          continue;
        }
        seenHandles.set(table, discovered.length);

        // Use .count() if available: the client cache returns a bigint, which
        // getStats would fail to sum with a number.
        if (typeof table.count === 'function') {
          const rowCount = Number(table.count());
          // Still need one row for field names
          let fields: string[] = [];
          if (rowCount > 0) {
            const first = table.iter()[Symbol.iterator]().next();
            if (!first.done) fields = Object.keys(first.value as object);
          }
          discovered.push({ name: key, module: moduleName, rowCount, fields });
          continue;
        }

        // Fallback: iterate once to count and peek first row for fields
        let rowCount = 0;
        let fields: string[] = [];
        for (const row of table.iter()) {
          if (rowCount === 0) fields = Object.keys(row as object);
          rowCount++;
        }
        discovered.push({ name: key, module: moduleName, rowCount, fields });
      } catch {
        // Skip if can't iterate
      }
    }
  }

  return discovered;
}

/**
 * Find a table by name across all modules
 */
/**
 * Collapse a table name to a form that ignores case AND separators, so the
 * snake_case db accessors match whatever casing a caller supplies:
 * `digital_twin` === `digitalTwin` === `DigitalTwin`.
 */
function normalizeTableName(name: string): string {
  return name.replace(/[^a-z0-9]/gi, '').toLowerCase();
}

/**
 * Never listed or queried here. `my_memory_files` gives an org agent every
 * project's notes (and, on an older agents module, every user's); only the memory tool and `agent_memory`, which filter by the asker,
 * may read it.
 */
const HIDDEN_TABLES = new Set(['mymemoryfiles']);
const hidden = (key: string) => HIDDEN_TABLES.has(normalizeTableName(key));

/** TABLE_METADATA is keyed on the snake_case server name; look it up separator- and
 *  case-insensitively so a camelCase accessor name resolves to the same entry. */
const METADATA_BY_NORMALIZED = new Map(Object.entries(TABLE_METADATA).map(([name, meta]) => [normalizeTableName(name), meta]));

function tableMetadata(name: string): TableMetadata | undefined {
  return METADATA_BY_NORMALIZED.get(normalizeTableName(name));
}

export function findTable(
  connections: SpacetimeConnections,
  tableName: string,
): { db: Record<string, unknown>; table: { iter: () => Iterable<unknown> }; module: AllModuleName; actualName: string } | null {
  if (hidden(tableName)) return null;
  for (const moduleName of getConnectedModuleNames(connections)) {
    const db = getModuleDb(connections, moduleName) as Record<string, unknown> | undefined;
    if (!db) continue;

    // Check exact name first
    const table = db[tableName] as { iter?: () => Iterable<unknown> } | undefined;
    if (table?.iter) {
      return { db, table: table as { iter: () => Iterable<unknown> }, module: moduleName, actualName: tableName };
    }

    // Fall back to a separator-insensitive match, so `digitalTwin` finds `digital_twin`.
    //
    // The db accessors are snake_case, but every tool schema here told the model to pass
    // camelCase ("digitalTwin") — and the old fallback only lowercased, comparing
    // "digital_twin" to "digitaltwin", which never matches. A model that believed the
    // tool description got a hard "Table not found" from get_table_info AND query_table.
    // (Models that called list_tables first got snake_case names and worked by luck,
    // which is why this wasn't universally broken.)
    for (const key of Object.keys(db)) {
      if (normalizeTableName(key) === normalizeTableName(tableName)) {
        const t = db[key] as { iter?: () => Iterable<unknown> } | undefined;
        if (t?.iter) {
          return { db, table: t as { iter: () => Iterable<unknown> }, module: moduleName, actualName: key };
        }
      }
    }
  }

  return null;
}

/**
 * Queryable registry for all SpacetimeDB tables.
 * Pure logic - no framework dependencies.
 */
export class TableRegistry {
  private connections: SpacetimeConnections;

  constructor(connections: SpacetimeConnections) {
    this.connections = connections;
  }

  /**
   * Update the connections reference (e.g. after reconnect)
   */
  setConnections(connections: SpacetimeConnections): void {
    this.connections = connections;
  }

  /**
   * List all available tables, optionally filtered by module
   */
  listTables(module?: AllModuleName): TableInfo[] {
    let discovered = discoverTables(this.connections);
    if (module) {
      discovered = discovered.filter((t) => t.module === module);
    }

    const result = discovered.map((t) => {
      const metadata = tableMetadata(t.name);
      return {
        ...t,
        description: metadata?.description ?? '(no description)',
        primaryKey: metadata?.primaryKey ?? null,
        indexes: metadata?.indexes ?? [],
      };
    });

    result.sort((a, b) => {
      if (a.module !== b.module) return a.module.localeCompare(b.module);
      return a.name.localeCompare(b.name);
    });

    return result;
  }

  /**
   * Get detailed information about a specific table
   */
  getTableInfo(
    tableName: string,
  ): TableInfo | { error: string; availableTables: Array<{ name: string; module: AllModuleName }> } {
    const found = findTable(this.connections, tableName);
    if (!found) {
      const discovered = discoverTables(this.connections);
      return {
        error: `Table "${tableName}" not found`,
        availableTables: discovered.map((t) => ({ name: t.name, module: t.module })),
      };
    }

    const rows = Array.from(found.table.iter());
    const fields = rows.length > 0 ? Object.keys(rows[0] as object) : [];
    const metadata = tableMetadata(found.actualName);

    return {
      name: found.actualName,
      module: found.module,
      rowCount: rows.length,
      fields,
      description: metadata?.description ?? '(no description)',
      primaryKey: metadata?.primaryKey ?? null,
      indexes: metadata?.indexes ?? [],
    };
  }

  /**
   * Query a table - list all, filter by field(s), sort, paginate, and project fields
   */
  queryTable(
    tableName: string,
    options?: {
      filterField?: string;
      filterValue?: string;
      filters?: Array<{ field: string; value: string }>;
      fields?: string[];
      sortBy?: string;
      sortOrder?: 'asc' | 'desc';
      offset?: number;
      limit?: number;
    },
  ):
    | QueryResult
    | {
        error: string;
        availableTables?: Array<{ name: string; module: AllModuleName; rowCount: number }>;
        availableFields?: string[];
      } {
    const found = findTable(this.connections, tableName);
    if (!found) {
      const discovered = discoverTables(this.connections);
      return {
        error: `Table "${tableName}" not found`,
        availableTables: discovered.map((t) => ({ name: t.name, module: t.module, rowCount: t.rowCount })),
      };
    }

    const limit = options?.limit ?? 50;
    const offset = options?.offset ?? 0;

    try {
      let rows = Array.from(found.table.iter()) as Record<string, unknown>[];

      // Rows carry camelCase keys. A field named in snake_case (the server's spelling) resolves
      // to the same key, as table names do; a name no row has stays as given and is reported.
      const known = rows.length > 0 ? Object.keys(rows[0]) : [];
      const unknownFields = new Set<string>();
      const fieldOf = (name: string) => {
        const key = known.find((k) => k === name) ?? known.find((k) => normalizeTableName(k) === normalizeTableName(name));
        if (key === undefined && known.length > 0) unknownFields.add(name);
        return key ?? name;
      };

      // Merge filterField/filterValue into filters array for unified handling
      const allFilters: Array<{ field: string; value: string }> = [];
      if (options?.filterField && options?.filterValue !== undefined) {
        allFilters.push({ field: options.filterField, value: options.filterValue });
      }
      if (options?.filters) {
        allFilters.push(...options.filters);
      }

      // Apply all filters (AND logic)
      for (const filter of allFilters) {
        const filterField = fieldOf(filter.field);
        const filterValue = filter.value;

        // Try index lookup only for single-filter case (indexes return one row)
        if (allFilters.length === 1) {
          const tableWithIndex = found.table as { [key: string]: { find?: (value: unknown) => unknown } };
          // A unique index may exist only under its snake_case accessor, so try the name as given too.
          // `find` compares with the key's own type and this value is a string, so it only fits a
          // string key. Any other key takes the scan below, an exact match on its text.
          const index = tableWithIndex[filter.field] ?? tableWithIndex[filterField];
          const key = rows[0]?.[filterField];
          if (index?.find && (key === undefined || typeof key === 'string')) {
            const foundRow = index.find(filterValue);
            rows = foundRow ? [foundRow as Record<string, unknown>] : [];
            continue;
          }
        }

        const want = String(filterValue).toLowerCase();
        rows = rows.filter((row) => {
          const fieldValue = row[filterField];
          if (fieldValue === undefined) return false;
          if (typeof fieldValue === 'string') return fieldValue.toLowerCase().includes(want);
          return filterTexts(fieldValue).some((t) => t.toLowerCase() === want);
        });
      }

      // Apply sort before pagination
      if (options?.sortBy) {
        const sortField = options.sortBy;
        if (rows.length > 0 && !rows.some((row) => sortField in row)) {
          return {
            error: `Cannot sort ${found.actualName} by "${sortField}": no row has that field`,
            availableFields: Object.keys(rows[0]),
          };
        }
        const sortDir = options?.sortOrder === 'desc' ? -1 : 1;
        rows.sort((a, b) => {
          const av = sortKey(a[sortField]);
          const bv = sortKey(b[sortField]);
          if (av === undefined && bv === undefined) return 0;
          if (av === undefined) return sortDir;
          if (bv === undefined) return -sortDir;
          if (typeof av === 'string' && typeof bv === 'string') {
            return av.localeCompare(bv) * sortDir;
          }
          if (typeof av === 'bigint' && typeof bv === 'bigint') {
            return (av < bv ? -1 : av > bv ? 1 : 0) * sortDir;
          }
          if (typeof av === 'number' && typeof bv === 'number') {
            return (av - bv) * sortDir;
          }
          return String(av).localeCompare(String(bv)) * sortDir;
        });
      }

      const totalCount = rows.length;
      rows = rows.slice(offset, offset + limit);

      // Determine fields from full rows before projecting
      const allFields = rows.length > 0 ? Object.keys(rows[0]) : [];

      // Project selected fields last (after filtering/sorting uses full rows)
      let outputFields = allFields;
      let outputRows: unknown[];
      if (options?.fields && options.fields.length > 0) {
        const selectedFields = options.fields.map(fieldOf);
        outputFields = selectedFields.filter((f) => allFields.includes(f));
        outputRows = rows.map((row) => {
          const projected: Record<string, unknown> = {};
          for (const f of outputFields) {
            projected[f] = (row as Record<string, unknown>)[f];
          }
          return serializeForJson(projected);
        });
      } else {
        outputRows = rows.map((row) => serializeForJson(row));
      }

      return {
        table: found.actualName,
        module: found.module,
        filter: options?.filterField ? { field: options.filterField, value: options.filterValue } : null,
        ...(allFilters.length > 0 ? { filters: allFilters } : {}),
        totalCount,
        returnedCount: outputRows.length,
        ...(offset > 0 ? { offset } : {}),
        fields: outputFields,
        ...(unknownFields.size > 0 ? { unknownFields: [...unknownFields] } : {}),
        rows: outputRows,
      };
    } catch (error) {
      return { error: `Failed to query table: ${error}` };
    }
  }

  /**
   * Search for text across multiple tables.
   *
   * Results are ranked by table priority (primary data tables first) and
   * samples are projected to key identifying fields to avoid returning
   * massive nested objects (like full DTDL model definitions).
   */
  searchTables(
    query: string,
    options?: {
      modules?: AllModuleName[];
      limit?: number;
    },
  ): { query: string; totalMatches: number; tableMatches: SearchResult[] } {
    const results: SearchResult[] = [];
    const searchModules = options?.modules || getConnectedModuleNames(this.connections);
    const queryLower = query.toLowerCase();
    const limit = options?.limit ?? 10;

    const discovered = discoverTables(this.connections);

    for (const tableInfo of discovered) {
      if (!searchModules.includes(tableInfo.module)) continue;

      const found = findTable(this.connections, tableInfo.name);
      if (!found) continue;

      try {
        // Collect matches without materializing all rows into an array first
        const matches: Record<string, unknown>[] = [];
        for (const row of found.table.iter()) {
          const r = row as Record<string, unknown>;
          for (const field of tableInfo.fields) {
            const value = r[field];
            if (typeof value === 'string' && value.toLowerCase().includes(queryLower)) {
              matches.push(r);
              break;
            }
          }
          // Cap sample collection — we only need 3 samples and a count,
          // but we still need to count total matches for the summary.
        }

        if (matches.length > 0) {
          results.push({
            table: tableInfo.name,
            module: tableInfo.module,
            matchCount: matches.length,
            sample: matches.slice(0, 3).map((row) => projectSampleRow(row, tableInfo.name)),
          });
        }
      } catch {
        // Skip tables that error
      }
    }

    return rankSearchResults(query, results, limit);
  }

  /**
   * Get row counts for all tables
   */
  getStats(module?: AllModuleName): {
    stats: Array<{ table: string; module: AllModuleName; rowCount: number; description: string | null }>;
    totalRows: number;
    totalTables: number;
    byModule: Record<string, number>;
  } {
    let discovered = discoverTables(this.connections);
    if (module) {
      discovered = discovered.filter((t) => t.module === module);
    }

    const stats = discovered.map((t) => ({
      table: t.name,
      module: t.module,
      rowCount: t.rowCount,
      description: tableMetadata(t.name)?.description ?? null,
    }));

    stats.sort((a, b) => {
      if (a.module !== b.module) return a.module.localeCompare(b.module);
      return a.table.localeCompare(b.table);
    });

    const byModule: Record<string, number> = {};
    for (const moduleName of getConnectedModuleNames(this.connections)) {
      byModule[moduleName] = stats.filter((s) => s.module === moduleName).reduce((sum, s) => sum + s.rowCount, 0);
    }

    return {
      stats,
      totalRows: stats.reduce((sum, s) => sum + s.rowCount, 0),
      totalTables: stats.length,
      byModule,
    };
  }
}
