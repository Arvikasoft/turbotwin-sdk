/**
 * Caller-scoped table tools (contract C1): with `resolveReadConnections` the
 * registry is built per call over the asker's core + telemetry ONLY — the
 * agent's org / mp / memory caches (my_chat_messages, admin_user, …) are
 * never listed or read.
 */
import { afterEach, describe, it, expect, vi } from 'vite-plus/test';
import { countOverHttp, createTableRegistryTools } from './table-registry.js';
import { CALLER_READ_REFUSAL } from './twin-tools.js';
import { cacheConnections, countLane, oneOffConnections, type Fixture } from '../__tests__/fixtures/one-off-project.js';

afterEach(() => vi.unstubAllGlobals());

const PROJECT: Fixture = {
  core: {
    digital_twin: [
      { twinId: 'caller-twin', dtmi: 'dtmi:test:Pump;1' },
      { twinId: 'other-twin', dtmi: 'dtmi:test:Valve;1' },
    ],
    twin_property: [
      { propertyId: 1n, twinId: 'caller-twin', name: 'NAME' },
      { propertyId: 2n, twinId: 'other-twin', name: 'name' },
      { propertyId: 3n, twinId: 'other-twin', name: 'pressure' },
    ],
    primitive_property_string: [
      { propertyId: 1n, twinId: 'caller-twin', value: 'Pump twin 1' },
      { propertyId: 2n, twinId: 'other-twin', value: 'Valve twin' },
    ],
    edit_journal: [],
  },
  telemetry: {
    primitive_telemetry_double: [{ streamId: 7n, streamName: 'caller-twin-flow', value: 42.5 }],
  },
};

const table = (rows: unknown[]) => ({ iter: () => rows, count: () => rows.length });

/** A full connection set, as the pooled caller manager or the agent would hold. */
function fullSet(tag: string) {
  return {
    core: { db: { digital_twin: table([{ twinId: `${tag}-twin`, dtmi: 'dtmi:x;1' }]) } },
    telemetry: { db: { primitive_telemetry_double: table([{ streamId: 1n, streamName: `${tag}-flow`, value: 1 }]) } },
    multiplayer: { db: { my_chat_messages: table([{ text: 'secret dm' }]) } },
    memory: { db: { my_memory_files: table([{ content: 'secret note' }]) } },
    org: { db: { admin_user: table([{ identity: 'admin' }]) } },
  } as any;
}

const byName = (tools: ReturnType<typeof createTableRegistryTools>) =>
  Object.fromEntries(tools.map((t) => [t.name, t])) as Record<string, any>;

describe('createTableRegistryTools caller-scoped reads', () => {
  it('refuses on a null resolution and never touches the static connections', async () => {
    const touched: PropertyKey[] = [];
    const statics = new Proxy(
      {},
      {
        get: (_t, k) => {
          touched.push(k);
          return undefined;
        },
      },
    ) as any;
    const tools = byName(createTableRegistryTools(statics, { resolveReadConnections: async () => null }));
    for (const t of Object.values(tools)) {
      expect(await t.invoke({ tableName: 'digital_twin', query: 'x' })).toBe(CALLER_READ_REFUSAL);
    }
    expect(touched).toEqual([]);
  });

  it('lists only the resolved core + telemetry tables, never org / mp / memory', async () => {
    const lane = countLane(PROJECT);
    vi.stubGlobal('fetch', lane.fetch);
    const caller = oneOffConnections(PROJECT);
    const others = fullSet('caller');
    const tools = byName(
      createTableRegistryTools(fullSet('agent'), {
        resolveReadConnections: async () => ({ ...others, ...caller.conns }),
        countRows: countOverHttp(lane.resolveSdkConfig),
      }),
    );
    const listed = await tools.list_tables.invoke({});
    expect(listed).toContain('digital_twin');
    expect(listed).toContain('primitive_telemetry_double');
    for (const hidden of ['my_chat_messages', 'my_memory_files', 'admin_user']) {
      expect(listed).not.toContain(hidden);
    }
    expect(await tools.query_table.invoke({ tableName: 'digital_twin' })).toContain('caller-twin');
    expect(await tools.query_table.invoke({ tableName: 'my_chat_messages' })).not.toContain('secret dm');
  });

  it('counts with COUNT(*) as the asker and reads no rows for list_tables, get_table_info, get_table_stats', async () => {
    const lane = countLane(PROJECT);
    vi.stubGlobal('fetch', lane.fetch);
    const caller = oneOffConnections(PROJECT);
    const tools = byName(
      createTableRegistryTools({} as any, {
        resolveReadConnections: async () => caller.conns,
        countRows: countOverHttp(lane.resolveSdkConfig),
      }),
    );
    await tools.list_tables.invoke({});
    await tools.query_table.invoke({ tableName: 'nope' });
    await tools.get_table_stats.invoke({ module: 'telemetry' });
    await tools.get_table_info.invoke({ tableName: 'twin_property' });
    expect(caller.queries).toEqual([]);
    // list_tables and a not-found query_table count nothing; get_table_info counts its one table.
    expect(lane.bodies).toEqual([
      'SELECT COUNT(*) AS n FROM primitive_telemetry_double',
      'SELECT COUNT(*) AS n FROM twin_property',
    ]);
  });

  it('list_tables answers names and fields with rowCount null, and sends no count', async () => {
    const lane = countLane(PROJECT);
    vi.stubGlobal('fetch', lane.fetch);
    const before = JSON.parse(await byName(createTableRegistryTools(cacheConnections(PROJECT))).list_tables.invoke({}));
    const caller = oneOffConnections(PROJECT);
    const after = JSON.parse(
      await byName(
        createTableRegistryTools({} as any, {
          resolveReadConnections: async () => caller.conns,
          countRows: countOverHttp(lane.resolveSdkConfig),
        }),
      ).list_tables.invoke({}),
    );
    expect(lane.bodies).toEqual([]);
    expect(after.tables).toEqual(before.tables.map((t: object) => ({ ...t, rowCount: null })));
    expect(after.rowCountNote).toMatch(/does not count rows/);
  });

  it('get_table_stats counts at most 20 tables per call, the documented ones first', async () => {
    const many: Fixture = { core: { ...PROJECT.core } };
    for (let i = 0; i < 30; i++) many.core[`extra_${String(i).padStart(2, '0')}`] = [{ id: i }];
    const lane = countLane(many);
    vi.stubGlobal('fetch', lane.fetch);
    const caller = oneOffConnections(many);
    const out = JSON.parse(
      await byName(
        createTableRegistryTools({} as any, {
          resolveReadConnections: async () => caller.conns,
          countRows: countOverHttp(lane.resolveSdkConfig),
        }),
      ).get_table_stats.invoke({}),
    );
    expect(lane.bodies).toHaveLength(20);
    expect(lane.bodies.slice(0, 2)).toEqual([
      'SELECT COUNT(*) AS n FROM digital_twin',
      'SELECT COUNT(*) AS n FROM twin_property',
    ]);
    const stat = (t: string) => out.stats.find((s: { table: string }) => s.table === t);
    expect(stat('digital_twin').rowCount).toBe(2);
    expect(stat('extra_29').rowCount).toBeNull();
    expect(out.totalRows).toBe(out.stats.reduce((s: number, e: { rowCount: number | null }) => s + (e.rowCount ?? 0), 0));
    expect(out.rowCountNote).toMatch(/at most 20 tables/);
  });

  it('a 429 on a count stops the counting and answers rowCount null, never a failed call', async () => {
    const many: Fixture = { core: { ...PROJECT.core } };
    for (let i = 0; i < 30; i++) many.core[`extra_${String(i).padStart(2, '0')}`] = [{ id: i }];
    const lane = countLane(many);
    let n = 0;
    vi.stubGlobal('fetch', async (url: string, init: { body: string }) =>
      ++n === 2 ? new Response('rate limited', { status: 429 }) : lane.fetch(url, init),
    );
    const caller = oneOffConnections(many);
    const out = JSON.parse(
      await byName(
        createTableRegistryTools({} as any, {
          resolveReadConnections: async () => caller.conns,
          countRows: countOverHttp(lane.resolveSdkConfig),
        }),
      ).get_table_stats.invoke({ module: 'core' }),
    );
    // The ones already in flight finish; the 20-count budget is not spent after a 429.
    expect(n).toBeLessThan(10);
    expect(out.stats.filter((s: { rowCount: unknown }) => s.rowCount === null).length).toBeGreaterThan(0);
    expect(out.rowCountNote).toMatch(/HTTP 429/);
  });

  it('a unique string-index filter fetches only the matching row', async () => {
    const caller = oneOffConnections(PROJECT);
    const tools = byName(createTableRegistryTools({} as any, { resolveReadConnections: async () => caller.conns }));
    expect(
      await tools.query_table.invoke({ tableName: 'digital_twin', filterField: 'twinId', filterValue: 'caller-twin' }),
    ).toContain('caller-twin');
    expect(caller.queries).toEqual(["SELECT * FROM digital_twin WHERE twin_id = 'caller-twin'"]);
  });

  it('a unique u64-index filter finds the row from its string value', async () => {
    const caller = oneOffConnections(PROJECT);
    const tools = byName(createTableRegistryTools({} as any, { resolveReadConnections: async () => caller.conns }));
    const filters = [{ field: 'propertyId', value: '2' }];
    const out = JSON.parse(await tools.query_table.invoke({ tableName: 'primitive_property_string', filters }));
    expect(out.rows).toEqual([{ propertyId: '2', twinId: 'other-twin', value: 'Valve twin' }]);
    expect(caller.queries).toEqual(['SELECT * FROM primitive_property_string WHERE property_id = 2']);
  });

  it('the static cache finds the same u64 row', async () => {
    const tools = byName(createTableRegistryTools(cacheConnections(PROJECT)));
    const filters = [{ field: 'propertyId', value: '2' }];
    const out = JSON.parse(await tools.query_table.invoke({ tableName: 'primitive_property_string', filters }));
    expect(out.totalCount).toBe(1);
    expect(out.rows).toEqual([{ propertyId: '2', twinId: 'other-twin', value: 'Valve twin' }]);
  });

  // A per-project agent with no org has no count lane: it still answers, with the reason, not as an empty project.
  it('a refused SQL lane answers rowCount null with the reason, never a refusal', async () => {
    const caller = oneOffConnections(PROJECT);
    const tools = byName(
      createTableRegistryTools({} as any, {
        resolveReadConnections: async () => caller.conns,
        countRows: countOverHttp(async () => 'this agent has no org configured to mint through.'),
      }),
    );
    const info = JSON.parse(await tools.get_table_info.invoke({ tableName: 'twin_property' }));
    expect(info).toMatchObject({ name: 'twin_property', rowCount: null, fields: ['propertyId', 'twinId', 'name'] });
    expect(info.rowCountNote).toBe('rowCount null: this agent has no org configured to mint through.');
    const stats = JSON.parse(await tools.get_table_stats.invoke({}));
    expect(stats.stats.every((s: { rowCount: unknown }) => s.rowCount === null)).toBe(true);
    expect(stats.totalRows).toBe(0);
  });

  // Same rows, two lanes: the old full cache and the caller lane give the same answers.
  it.each([
    ['get_table_info', { tableName: 'twin_property' }],
    ['get_table_info', { tableName: 'digitalTwin' }],
    ['get_table_info', { tableName: 'nope' }],
    ['get_table_stats', {}],
    ['get_table_stats', { module: 'telemetry' }],
    ['query_table', { tableName: 'twin_property' }],
    ['query_table', { tableName: 'twin_property', filterField: 'name', filterValue: 'NA' }],
    ['query_table', { tableName: 'digital_twin', filterField: 'twinId', filterValue: 'other-twin' }],
    ['query_table', { tableName: 'digital_twin', filterField: 'twinId', filterValue: 'other' }],
    ['query_table', { tableName: 'digital_twin', filterField: 'dtmi', filterValue: 'Pump' }],
    ['query_table', { tableName: 'primitive_property_string', filterField: 'twinId', filterValue: 'other-twin' }],
    [
      'query_table',
      {
        tableName: 'twin_property',
        filters: [
          { field: 'twinId', value: 'other-twin' },
          { field: 'name', value: 'PRESS' },
        ],
      },
    ],
    [
      'query_table',
      { tableName: 'twin_property', sortBy: 'name', sortOrder: 'desc', offset: 1, limit: 2, fields: ['name'] },
    ],
  ])('%s %j answers the same as over the full cache', async (name, args) => {
    const lane = countLane(PROJECT);
    vi.stubGlobal('fetch', lane.fetch);
    const before = await byName(createTableRegistryTools(cacheConnections(PROJECT)))[name].invoke(args);
    const caller = oneOffConnections(PROJECT);
    const after = await byName(
      createTableRegistryTools({} as any, {
        resolveReadConnections: async () => caller.conns,
        countRows: countOverHttp(lane.resolveSdkConfig),
      }),
    )[name].invoke(args);
    expect(before).not.toMatch(/^Failed|^No project|Cannot mix/);
    expect(after).toBe(before);
  });

  // search_tables never reads a value table, so it answers as the full cache without them, and names them.
  it.each([
    [{ query: 'twin' }, ['primitive_property_string']],
    [{ query: 'valve', modules: ['core'] }, ['primitive_property_string']],
    [{ query: 'flow', limit: 1 }, ['primitive_property_string']],
    [{ query: 'flow', modules: ['telemetry'] }, []],
  ])('search_tables %j answers as the full cache minus the value tables', async (args, skipped) => {
    const lane = countLane(PROJECT);
    vi.stubGlobal('fetch', lane.fetch);
    const { primitive_property_string: _values, ...core } = PROJECT.core;
    const before = JSON.parse(
      await byName(createTableRegistryTools(cacheConnections({ ...PROJECT, core }))).search_tables.invoke(args),
    );
    const caller = oneOffConnections(PROJECT);
    const after = JSON.parse(
      await byName(
        createTableRegistryTools({} as any, {
          resolveReadConnections: async () => caller.conns,
          countRows: countOverHttp(lane.resolveSdkConfig),
        }),
      ).search_tables.invoke(args),
    );
    expect(after).toEqual({ ...before, ...(skipped.length ? { skipped: expect.any(Array) } : {}) });
    expect((after.skipped ?? []).map((s: { table: string }) => s.table)).toEqual(skipped);
    expect(caller.queries).not.toContain('SELECT * FROM primitive_property_string');
  });

  it('query_table on a value table sends an exact twinId WHERE, never a bare SELECT *', async () => {
    const lane = countLane(PROJECT);
    vi.stubGlobal('fetch', lane.fetch);
    const caller = oneOffConnections(PROJECT);
    const tools = byName(
      createTableRegistryTools({} as any, {
        resolveReadConnections: async () => caller.conns,
        countRows: countOverHttp(lane.resolveSdkConfig),
      }),
    );
    const hit = await tools.query_table.invoke({
      tableName: 'primitive_property_string',
      filterField: 'twinId',
      filterValue: 'caller-twin',
    });
    expect(hit).toContain('Pump twin 1');
    expect(hit).not.toContain('Valve twin');
    expect(caller.queries).toEqual(["SELECT * FROM primitive_property_string WHERE twin_id = 'caller-twin'"]);

    // No exact hit, or no indexed filter: refused before any whole read.
    caller.queries.length = 0;
    expect(
      await tools.query_table.invoke({
        tableName: 'primitive_property_string',
        filterField: 'twinId',
        filterValue: 'caller',
      }),
    ).toMatch(/^No row has exactly those values, and primitive_property_string holds property values/);
    expect(await tools.query_table.invoke({ tableName: 'primitive_property_string' })).toMatch(
      /never read whole\. Filter with an exact value on an indexed field \(propertyId, twinId\)/,
    );
    expect(caller.queries).toEqual(["SELECT * FROM primitive_property_string WHERE twin_id = 'caller'"]);
    expect(lane.bodies).toEqual([]);
  });

  it('a table that grows with twins is read whole only under the row cap', async () => {
    const counted = (n: number) => async () =>
      new Response(
        JSON.stringify([{ schema: { elements: [{ name: { some: 'n' }, algebraic_type: { U64: [] } }] }, rows: [[n]] }]),
        { status: 200 },
      );
    const caller = oneOffConnections(PROJECT);
    const tools = byName(
      createTableRegistryTools({} as any, {
        resolveReadConnections: async () => caller.conns,
        countRows: countOverHttp(countLane(PROJECT).resolveSdkConfig),
      }),
    );
    vi.stubGlobal('fetch', counted(50_001));
    expect(await tools.query_table.invoke({ tableName: 'twin_property', filterField: 'name', filterValue: 'x' })).toBe(
      'twin_property has 50001 rows, more than one call reads whole (50000). Filter with an exact value on an indexed field (propertyId, twinId).',
    );
    const search = JSON.parse(await tools.search_tables.invoke({ query: 'twin', modules: ['core'] }));
    expect(search.skipped.map((s: { table: string }) => s.table)).toEqual([
      'digital_twin',
      'twin_property',
      'primitive_property_string',
    ]);
    // edit_journal has no twin id column: read whole, unchecked.
    expect(caller.queries).toEqual(['SELECT * FROM edit_journal']);

    vi.stubGlobal('fetch', counted(50_000));
    expect(await tools.query_table.invoke({ tableName: 'twin_property', filterField: 'name', filterValue: 'NA' })).toContain(
      '"NAME"',
    );
  });

  it('without a resolver uses the static connections as before', async () => {
    const tools = byName(createTableRegistryTools(fullSet('agent')));
    expect(await tools.query_table.invoke({ tableName: 'digital_twin' })).toContain('agent-twin');
    // An org agent's my_memory_files holds every project's notes: never through the generic tools.
    expect(await tools.list_tables.invoke({})).not.toContain('my_memory_files');
    expect(await tools.query_table.invoke({ tableName: 'my_memory_files' })).not.toContain('secret note');
  });
});
