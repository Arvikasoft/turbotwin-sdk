/**
 * Per-call config on the temporal tools: a string from resolveSdkConfig is a
 * refusal (no request), a config is the ONLY bearer the request carries.
 * Names/types/property ids resolve from the caller's live cache
 * (resolveReadConnections) or, without one, the static connections.
 */
import { describe, it, expect, vi, afterEach } from 'vite-plus/test';
import type { StructuredToolInterface } from '@langchain/core/tools';
import type { SdkConfig, SpacetimeConnections } from '@turbotwin/sdk';
import { createTemporalTools } from './temporal-tools.js';
import { CALLER_READ_REFUSAL } from './twin-tools.js';
import { oneOffConnections, type Fixture } from '../__tests__/fixtures/one-off-project.js';

const base = {
  stdbUri: 'wss://h',
  stdbCoreModule: 'agent-core',
  stdbTelemetryModule: 'agent-telemetry',
  stdbMemoryModule: 'm',
  stdbMultiplayerModule: 'mp',
  stdbToken: 'agent-token',
} as SdkConfig;

const minted = async (): Promise<SdkConfig> => ({
  ...base,
  stdbToken: 'minted',
  stdbCoreModule: 'o-p-core',
  stdbTelemetryModule: 'o-p-telemetry',
});

const byName = (tools: ReturnType<typeof createTemporalTools>, name: string) =>
  tools.find((t) => t.name === name) as StructuredToolInterface;

const ISO = '2025-01-25T12:00:00Z';
const args = { streamName: 's', streamId: null, streamType: 'Double' as const, timeAgo: ISO };
const rows = (r: unknown[]) => ({ iter: () => r });

/** A project cache: three streams (two "momentum"), one twin with a double property. */
const project = {
  telemetry: {
    db: {
      primitive_telemetry_double: rows([
        { streamId: 1n, streamName: 'iss-adco-cmg-momentum', value: 2822 },
        { streamId: 2n, streamName: 'iss-adco-wheel-momentum', value: 5 },
      ]),
      primitive_telemetry_string: rows([{ streamId: 1n, streamName: 'iss-mode', value: 'auto' }]),
    },
  },
  core: {
    db: {
      twin_property: rows([{ twinId: 'pump-3', name: 'flowRate', propertyId: 10n }]),
      primitive_property_double: {
        propertyId: { find: (id: bigint) => (id === 10n ? { propertyId: 10n, value: 4 } : undefined) },
      },
    },
  },
} as unknown as SpacetimeConnections;

/** The same project as rows, for a caller lane that reads with one-off queries. */
const PROJECT: Fixture = {
  core: {
    digital_twin: [{ twinId: 'pump-3', dtmi: 'dtmi:x:Pump;1' }],
    twin_property: [{ twinId: 'pump-3', name: 'flowRate', propertyId: 10n }],
    primitive_property_double: [{ propertyId: 10n, twinId: 'pump-3', value: 4 }],
    twin_telemetry_link: [],
  },
  telemetry: {
    primitive_telemetry_double: [
      { streamId: 1n, streamName: 'iss-adco-cmg-momentum', value: 2822 },
      { streamId: 2n, streamName: 'iss-adco-wheel-momentum', value: 5 },
    ],
    primitive_telemetry_string: [{ streamId: 1n, streamName: 'iss-mode', value: 'auto' }],
  },
};

/** Static connections that fail the test if anything reads them. */
const untouchable = new Proxy(
  {},
  {
    get: (_t, p) => {
      throw new Error(`static connections read: ${String(p)}`);
    },
  },
) as SpacetimeConnections;

function stubFetch() {
  const fetchSpy = vi.fn(async (_url: string, _init?: RequestInit) => new Response('[]', { status: 200 }));
  vi.stubGlobal('fetch', fetchSpy);
  return fetchSpy;
}

afterEach(() => vi.unstubAllGlobals());

describe('createTemporalTools resolveSdkConfig', () => {
  it('a string is a refusal: returned as { error }, no request sent', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools(project, { sdkConfig: base, resolveSdkConfig: async () => 'nope: no project' });
    for (const [name, a] of [
      ['query_telemetry_as_of', args],
      ['query_property_as_of', { twinId: 'pump-3', propertyName: 'flowRate', timeAgo: ISO }],
      ['query_temporal', { module: 'core', sql: 'SELECT * FROM digital_twin' }],
    ] as const) {
      const out = await byName(tools, name).invoke(a as never);
      expect(JSON.parse(out as string).error).toBe('nope: no project');
    }
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('a config is used as-is: one fetch to its db with its token', async () => {
    const fetchSpy = stubFetch();
    const kinds: string[] = [];
    const tools = createTemporalTools({} as never, {
      sdkConfig: base,
      resolveSdkConfig: async (kind) => {
        kinds.push(kind);
        return minted();
      },
    });
    await byName(tools, 'query_telemetry_as_of').invoke(args);
    expect(kinds).toEqual(['telemetry']);
    expect(fetchSpy).toHaveBeenCalledOnce();
    const [url, init] = fetchSpy.mock.calls[0];
    expect(url).toBe('https://h/v1/database/o-p-telemetry/sql');
    expect((init!.headers as Record<string, string>).Authorization).toBe('Bearer minted');
  });

  it('registers query_temporal only with resolveSdkConfig', () => {
    expect(createTemporalTools({} as never, { sdkConfig: base }).map((t) => t.name)).toEqual([
      'query_telemetry_as_of',
      'query_property_as_of',
    ]);
    expect(createTemporalTools({} as never, { sdkConfig: base, resolveSdkConfig: minted }).map((t) => t.name)).toEqual([
      'query_telemetry_as_of',
      'query_property_as_of',
      'query_temporal',
    ]);
  });
});

describe('query_telemetry_as_of name resolution', () => {
  it("a fragment resolves over the caller's streams (one-off reads): one fetch with the exact name and table", async () => {
    const fetchSpy = stubFetch();
    const caller = oneOffConnections(PROJECT);
    const tools = createTemporalTools(untouchable, {
      sdkConfig: base,
      resolveSdkConfig: minted,
      resolveReadConnections: async () => caller.conns,
    });
    await byName(tools, 'query_telemetry_as_of').invoke({ streamName: 'CMG momentum', timeAgo: ISO });
    expect(fetchSpy).toHaveBeenCalledOnce();
    expect(fetchSpy.mock.calls[0][1]!.body).toBe(
      `SELECT * FROM primitive_telemetry_double AS OF '${ISO}' WHERE stream_name = 'iss-adco-cmg-momentum'`,
    );
    expect(caller.queries).toContain('SELECT * FROM primitive_telemetry_double');
  });

  it("query_property_as_of resolves the property over the caller's one twin", async () => {
    const fetchSpy = stubFetch();
    const caller = oneOffConnections(PROJECT);
    const tools = createTemporalTools(untouchable, {
      sdkConfig: base,
      resolveSdkConfig: minted,
      resolveReadConnections: async () => caller.conns,
    });
    await byName(tools, 'query_property_as_of').invoke({ twinId: 'pump-3', propertyName: 'FLOWRATE', timeAgo: ISO });
    expect(fetchSpy.mock.calls[0][1]!.body).toBe(
      `SELECT * FROM primitive_property_double AS OF '${ISO}' WHERE property_id = 10`,
    );
    expect(caller.queries).toContain("SELECT * FROM twin_property WHERE twin_id = 'pump-3'");
  });

  it('an ambiguous fragment returns candidates and sends no request (static connections)', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools(project, { sdkConfig: base, resolveSdkConfig: minted });
    const out = JSON.parse(
      (await byName(tools, 'query_telemetry_as_of').invoke({ streamName: 'momentum', timeAgo: ISO })) as string,
    );
    expect(out.found).toBe(false);
    expect(out.candidates).toEqual([
      { streamName: 'iss-adco-cmg-momentum', type: 'Double' },
      { streamName: 'iss-adco-wheel-momentum', type: 'Double' },
    ]);
    expect(out.hint).toMatch(/ask the user which one/);
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('streamId without streamType is refused with no request', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools(project, { sdkConfig: base, resolveSdkConfig: minted });
    const out = JSON.parse((await byName(tools, 'query_telemetry_as_of').invoke({ streamId: '1', timeAgo: ISO })) as string);
    expect(out.error).toMatch(/needs streamType/);
    expect(fetchSpy).not.toHaveBeenCalled();
  });
});

describe('query_temporal', () => {
  it('rejects non-SELECT and multi-statement SQL with no request', async () => {
    const fetchSpy = stubFetch();
    const resolve = vi.fn(minted);
    const tools = createTemporalTools({} as never, { sdkConfig: base, resolveSdkConfig: resolve });
    for (const sql of ['DELETE FROM digital_twin', 'SELECT * FROM digital_twin; DROP TABLE x', '  selected_rows']) {
      const out = JSON.parse((await byName(tools, 'query_temporal').invoke({ module: 'core', sql })) as string);
      expect(out.error).toBeTruthy();
    }
    expect(resolve).not.toHaveBeenCalled();
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it("a ';' inside a quoted value is data; one trailing ';' is dropped before sending", async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools({} as never, { sdkConfig: base, resolveSdkConfig: minted });
    const dtmi = "SELECT * FROM digital_twin WHERE dtmi = 'dtmi:import:DrillHole;1'";
    const escaped = "SELECT * FROM digital_twin WHERE name = 'it''s; fine'";
    const all = 'SELECT * FROM digital_twin ALL';
    for (const [sql, sent] of [
      [dtmi, dtmi],
      [escaped, escaped],
      [`${dtmi};`, dtmi],
      // The server reads a trailing `ALL;` as a table alias and returns current rows.
      [`${all} ; `, all],
    ]) {
      fetchSpy.mockClear();
      const out = JSON.parse((await byName(tools, 'query_temporal').invoke({ module: 'core', sql })) as string);
      expect(out.error).toBeUndefined();
      expect(fetchSpy.mock.calls[0][1]!.body).toBe(sent);
    }
  });

  it('refuses a second statement, also after a quoted value', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools({} as never, { sdkConfig: base, resolveSdkConfig: minted });
    for (const sql of [
      "SELECT * FROM digital_twin WHERE dtmi = 'dtmi:x:Y;1'; DELETE FROM digital_twin",
      "SELECT * FROM t WHERE a = 'it''s'; SELECT 1",
      'SELECT 1;;',
    ]) {
      const out = JSON.parse((await byName(tools, 'query_temporal').invoke({ module: 'core', sql })) as string);
      expect(out.error).toMatch(/one statement/);
    }
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('runs a SELECT on the minted db for the module', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools({} as never, { sdkConfig: base, resolveSdkConfig: minted });
    const sql = "SELECT * FROM primitive_telemetry_double BETWEEN 6 HOURS AGO AND NOW SAMPLE 50 WHERE stream_name = 'x'";
    const out = JSON.parse((await byName(tools, 'query_temporal').invoke({ module: 'telemetry', sql })) as string);
    expect(out).toEqual({ rowCount: 0, rows: [], truncated: false, sql });
    const [url, init] = fetchSpy.mock.calls[0];
    expect(url).toBe('https://h/v1/database/o-p-telemetry/sql');
    expect(init!.body).toBe(sql);
  });
});

describe('query_property_as_of', () => {
  it('reads primitive_property_<type> by property_id on the core db', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools(project, { sdkConfig: base, resolveSdkConfig: minted });
    await byName(tools, 'query_property_as_of').invoke({ twinId: 'pump-3', propertyName: 'FLOWRATE', timeAgo: ISO });
    const [url, init] = fetchSpy.mock.calls[0];
    expect(url).toBe('https://h/v1/database/o-p-core/sql');
    expect(init!.body).toBe(`SELECT * FROM primitive_property_double AS OF '${ISO}' WHERE property_id = 10`);
  });

  it('a property not in the live cache sends no request', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools(project, { sdkConfig: base, resolveSdkConfig: minted });
    const out = JSON.parse(
      (await byName(tools, 'query_property_as_of').invoke({
        twinId: 'pump-3',
        propertyName: 'gone',
        timeAgo: ISO,
      })) as string,
    );
    expect(out).toMatchObject({ found: false, error: 'no such property now' });
    expect(fetchSpy).not.toHaveBeenCalled();
  });
});

describe('resolveReadConnections', () => {
  it('null is a refusal; the static connections are never read', async () => {
    const fetchSpy = stubFetch();
    const tools = createTemporalTools(untouchable, {
      sdkConfig: base,
      resolveSdkConfig: minted,
      resolveReadConnections: async () => null,
    });
    expect(await byName(tools, 'query_telemetry_as_of').invoke({ streamName: 'momentum', timeAgo: ISO })).toBe(
      CALLER_READ_REFUSAL,
    );
    expect(
      await byName(tools, 'query_property_as_of').invoke({ twinId: 'pump-3', propertyName: 'flowRate', timeAgo: ISO }),
    ).toBe(CALLER_READ_REFUSAL);
    expect(fetchSpy).not.toHaveBeenCalled();
  });
});
