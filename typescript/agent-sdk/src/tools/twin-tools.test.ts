/**
 * Caller-scoped reads (contract C1): with `resolveReadConnections` the seven
 * read tools run on the ASKER's project set, refuse on null, and never touch
 * the static connections. Without it they read the static set as before.
 */
import { describe, it, expect } from 'vite-plus/test';
import { createTwinTools, CALLER_READ_REFUSAL } from './twin-tools.js';
import { createTableRegistryTools } from './table-registry.js';
import { cacheConnections, oneOffConnections, type Fixture } from '../__tests__/fixtures/one-off-project.js';

const READ_TOOLS = [
  'get_twin_info',
  'list_twins',
  'get_recent_telemetry',
  'list_telemetry_streams',
  'list_edits',
  'find_twins_missing',
  'query_collected_rows',
];

/** Records any property access — proves the static set is never read. */
function untouchable() {
  const touched: PropertyKey[] = [];
  const conns = new Proxy(
    {},
    {
      get: (_t, k) => {
        touched.push(k);
        return undefined;
      },
    },
  ) as any;
  return { conns, touched };
}

const ASSAYS = JSON.stringify(Array.from({ length: 300 }, (_, i) => ({ from_m: i, to_m: i + 1, au_gpt: i / 10 })));

/** A minimal in-memory project: one twin (with a collected property), one stream link, one double reading. */
function fakeProject(twinId: string) {
  const twin = { twinId, dtmi: 'dtmi:test:Pump;1' };
  return {
    core: {
      db: {
        digital_twin: { iter: () => [twin], twinId: { find: (id: string) => (id === twinId ? twin : undefined) } },
        twin_property: { iter: () => [{ twinId, name: 'assays', propertyId: 1n }] },
        // A collected property past the 4 KB tool clip: query_collected_rows reads it whole.
        primitive_property_string: { iter: () => [{ propertyId: 1n, value: ASSAYS }] },
        dtdl_interface: { iter: () => [], dtmi: { find: () => ({ displayName: 'Pump' }) } },
        twin_telemetry_link: { iter: () => [{ linkId: 1n, twinId, streamName: `${twinId}-flow` }] },
        edit_journal: { iter: () => [] },
        // A Static twin with no position: find_twins_missing flags it.
        turbotwin_metadata: { iter: () => [{ twinId, locationMode: { tag: 'Static' } }] },
        twin_position: { iter: () => [] },
      },
    },
    telemetry: {
      db: {
        primitive_telemetry_double: {
          iter: () => [{ streamId: 7n, streamName: `${twinId}-flow`, value: 42.5, eventTime: '2026-09-28T00:00:00Z' }],
        },
      },
    },
  } as any;
}

/** Two twins, a configured display-name property, a collected property, a stream. */
const PROJECT: Fixture = {
  core: {
    digital_twin: [
      { twinId: 'caller-twin', dtmi: 'dtmi:test:Pump;1' },
      { twinId: 'other-twin', dtmi: 'dtmi:test:Valve;1' },
    ],
    twin_property: [
      { propertyId: 1n, twinId: 'caller-twin', name: 'assays' },
      { propertyId: 2n, twinId: 'caller-twin', name: 'name' },
      { propertyId: 3n, twinId: 'other-twin', name: 'label' },
      { propertyId: 4n, twinId: 'other-twin', name: 'pressure' },
    ],
    primitive_property_string: [
      { propertyId: 1n, twinId: 'caller-twin', value: ASSAYS },
      { propertyId: 2n, twinId: 'caller-twin', value: 'Pump 1' },
      { propertyId: 3n, twinId: 'other-twin', value: "Valve 'A'" },
    ],
    primitive_property_double: [{ propertyId: 4n, twinId: 'other-twin', value: 3.5 }],
    system_config: [{ configKey: 'display_name_property', configValue: 'label' }],
    dtdl_interface: [
      { dtmi: 'dtmi:test:Pump;1', displayName: 'Pump' },
      { dtmi: 'dtmi:test:Valve;1', displayName: 'Valve' },
    ],
    twin_telemetry_link: [{ linkId: 1n, twinId: 'caller-twin', streamName: 'caller-twin-flow', telemetryName: 'flow' }],
    edit_journal: [{ editId: 1n, actorLabel: 'ann', kind: { tag: 'Move' }, summary: 'moved caller-twin' }],
    turbotwin_metadata: [
      { twinId: 'caller-twin', locationMode: { tag: 'Static' } },
      { twinId: 'other-twin', locationMode: { tag: 'Dynamic' } },
    ],
    twin_position: [],
    twin_asset_binding: [],
    model_asset_binding: [{ dtmi: 'dtmi:test:Pump;1' }],
  },
  telemetry: {
    primitive_telemetry_double: [
      { streamId: 7n, streamName: 'caller-twin-flow', value: 42.5, eventTime: '2026-09-28T00:00:00Z' },
    ],
  },
};

const byName = (tools: ReturnType<typeof createTwinTools>) =>
  Object.fromEntries(tools.map((t) => [t.name, t])) as Record<string, any>;

describe('createTwinTools caller-scoped reads', () => {
  it('refuses every read on a null resolution and never touches the static connections', async () => {
    const { conns, touched } = untouchable();
    const tools = byName(createTwinTools(conns, { resolveReadConnections: async () => null }));
    for (const name of READ_TOOLS) {
      expect(await tools[name].invoke({ twinId: 'x', kind: 'location', property: 'assays' })).toBe(CALLER_READ_REFUSAL);
    }
    expect(touched).toEqual([]);
  });

  it("a resolver's stated reason reaches the model, for reads and the write", async () => {
    const { conns, touched } = untouchable();
    const why = 'you are not on a project page (your page is /org).';
    const tools = byName(
      createTwinTools(conns, { resolveReadConnections: async () => why, resolveCallerConnections: async () => why }),
    );
    for (const name of READ_TOOLS) {
      expect(await tools[name].invoke({ twinId: 'x', kind: 'location', property: 'assays' })).toBe(
        `I can't read your project right now: ${why}`,
      );
    }
    expect(touched).toEqual([]);
    const write = await tools.update_twin_property.invoke({ twinId: 'x', propertyName: 'p', propertyValue: '1' });
    expect(write).toContain(why);
    expect(write).toContain('No changes were made.');
  });

  it('reads from the resolved set, resolving per call, with one-off queries only', async () => {
    const { conns, touched } = untouchable();
    const caller = oneOffConnections(PROJECT);
    let calls = 0;
    const tools = byName(
      createTwinTools(conns, {
        resolveReadConnections: async () => {
          calls++;
          return caller.conns;
        },
      }),
    );

    expect(await tools.list_twins.invoke({})).toContain('caller-twin');
    expect(await tools.get_twin_info.invoke({ twinId: 'caller-twin' })).toContain('dtmi:test:Pump;1');
    expect(await tools.get_recent_telemetry.invoke({})).toContain('42.5');
    expect(await tools.list_telemetry_streams.invoke({})).toContain('caller-twin-flow');
    expect(await tools.list_edits.invoke({})).not.toBe(CALLER_READ_REFUSAL);
    expect(JSON.parse(await tools.find_twins_missing.invoke({ kind: 'location' })).twinIds).toEqual(['caller-twin']);
    expect(ASSAYS.length).toBeGreaterThan(4096);
    const at = JSON.parse(
      await tools.query_collected_rows.invoke({ twinId: 'caller-twin', property: 'assays', depthAt: 250.5 }),
    );
    expect(at.rows).toEqual([{ from_m: 250, to_m: 251, au_gpt: 25 }]);
    expect(calls).toBe(7);
    expect(touched).toEqual([]);
    // One twin's reads name that twin: get_twin_info never reads another twin's values.
    const twinValues = caller.queries.filter((q) => q.startsWith('SELECT * FROM primitive_property_string'));
    expect(twinValues.length).toBeGreaterThan(0);
    for (const q of twinValues) expect(q).toMatch(/WHERE twin_id = 'caller-twin'$/);
  });

  // What a model does on a cut result: it follows the note to the value, on both lanes.
  it('the reads the get_twin_info cut note names return the value past the cut', async () => {
    const twinId = 'wide-twin';
    const props = Array.from({ length: 30 }, (_, i) => ({ propertyId: BigInt(1000 + i), twinId, name: `p${i}` }));
    const wide: Fixture = {
      core: {
        digital_twin: [{ twinId, dtmi: 'dtmi:test:Pump;1' }],
        dtdl_interface: [{ dtmi: 'dtmi:test:Pump;1', displayName: 'Pump' }],
        twin_property: props,
        primitive_property_double: [{ propertyId: 1027n, twinId, value: 148.2 }],
      },
    };
    const caller = oneOffConnections(wide);
    for (const set of [
      { twin: createTwinTools(cacheConnections(wide)), table: createTableRegistryTools(cacheConnections(wide)) },
      {
        twin: createTwinTools({} as any, { resolveReadConnections: async () => caller.conns }),
        table: createTableRegistryTools({} as any, { resolveReadConnections: async () => caller.conns }),
      },
    ]) {
      const queryTable = byName(set.table as any).query_table;
      const info = JSON.parse(await byName(set.twin).get_twin_info.invoke({ twinId }));
      expect(info.properties.map((p: { name: string }) => p.name)).not.toContain('p27');
      const wanted = info.moreProperties.find((p: { name: string }) => p.name === 'p27');
      const value = JSON.parse(
        await queryTable.invoke({
          tableName: wanted.table,
          filters: [{ field: 'propertyId', value: wanted.propertyId }],
        }),
      );
      expect(value.rows.map((r: { value: number }) => r.value)).toEqual([148.2]);
      const names = JSON.parse(
        await queryTable.invoke({
          tableName: 'twin_property',
          filters: [{ field: 'twinId', value: twinId }],
          limit: info.propertyCount,
        }),
      );
      expect(names.returnedCount).toBe(30);
    }
  });

  // Same rows, two lanes: the old full cache and the one-off reads give the same answers.
  it.each([
    ['get_twin_info', { twinId: 'caller-twin' }],
    ['get_twin_info', { twinId: 'other-twin' }],
    ['get_twin_info', { twinId: 'missing' }],
    ['list_twins', {}],
    ['list_twins', { dtmi: 'dtmi:test:Valve;1', limit: 5 }],
    ['list_twins', { dtmi: 'Valve', limit: 1 }],
    ['get_recent_telemetry', { streamName: 'flow' }],
    ['list_telemetry_streams', { query: 'flow' }],
    ['list_edits', {}],
    ['find_twins_missing', { kind: 'location' }],
    ['find_twins_missing', { kind: 'binding' }],
    [
      'query_collected_rows',
      { twinId: 'caller-twin', property: 'ASSAYS', where: [{ field: 'au_gpt', op: 'gt', value: 29.5 }] },
    ],
    ['query_collected_rows', { twinId: 'caller-twin', property: 'nope' }],
  ])('%s %j answers the same over one-off reads as over the full cache', async (name, args) => {
    const before = await byName(createTwinTools(cacheConnections(PROJECT)))[name].invoke(args);
    const caller = oneOffConnections(PROJECT);
    const after = await byName(createTwinTools({} as any, { resolveReadConnections: async () => caller.conns }))[
      name
    ].invoke(args);
    expect(before).not.toMatch(/^Failed|^No project|Cannot mix/);
    expect(after).toBe(before);
    expect(caller.queries.length).toBeGreaterThan(0);
  });

  it('list_edits with from/to reads journal_history on the resolved connection', async () => {
    const caller = oneOffConnections(PROJECT);
    const calls: unknown[] = [];
    caller.conns.core.procedures = {
      journalHistory: async (a: unknown) => {
        calls.push(a);
        return {
          rows: [
            { editId: 7n, at: '2026-10-02T00:00:00Z', kind: { tag: 'TwinDeleted' }, actorLabel: 'ann', summary: 'old' },
          ],
          total: 1,
          nextOffset: undefined,
          historyFloor: undefined,
        };
      },
    };
    const tools = byName(createTwinTools({} as any, { resolveReadConnections: async () => caller.conns }));
    const out = JSON.parse(await tools.list_edits.invoke({ from: '2026-10-01T00:00:00Z' }));
    expect(out).toMatchObject({ source: 'history', totalCount: 1, edits: [{ editId: '7', summary: 'old' }] });
    expect(calls).toHaveLength(1);
    expect(caller.queries).toEqual([]);
  });

  it('without a resolver reads the static connections as before', async () => {
    const tools = byName(createTwinTools(fakeProject('static-twin')));
    expect(await tools.list_twins.invoke({})).toContain('static-twin');
    expect(await tools.list_telemetry_streams.invoke({})).toContain('static-twin-flow');
  });
});

// ── Agent undo ──────────────────
import { runInAgentContext } from '../base-agent.js';
import { withEditProvenance } from './edit-provenance.js';

type Row = {
  editId: bigint;
  kind: { tag: string };
  summary: string;
  actorLabel: string;
  targetIds: string[];
  sessionId?: string;
  undoneBy?: bigint;
  at?: unknown;
};

/** A core connection whose journal + undo reducer follow the server's rules
 *  that matter here: the conflict rule (a later live row on the same target
 *  blocks) and Undo rows journaled under the connection's declared provenance. */
function journalCore(rows: Row[]) {
  let provenance: string | undefined;
  const undone: bigint[] = [];
  /** `set_edit_group` calls, in order (a turn opens one group). */
  const groupCalls: boolean[] = [];
  const core = {
    db: { edit_journal: { iter: () => rows } },
    reducers: {
      setEditProvenance: async (a: { provenance: string }) => {
        provenance = a.provenance;
      },
      setEditGroup: async (a: { open: boolean }) => {
        groupCalls.push(a.open);
      },
      undoEdit: async ({ editId }: { editId: bigint }) => {
        const e = rows.find((r) => r.editId === editId)!;
        const c = rows.find(
          (r) => r.editId > editId && r.undoneBy == null && r.targetIds.some((t) => e.targetIds.includes(t)),
        );
        if (c)
          throw new Error(
            `EditConflict: edit #${c.editId} (${c.kind.tag} by ${c.actorLabel}) changed the same target after edit #${editId} — undo that edit first.`,
          );
        const id = BigInt(rows.length + 1);
        rows.push({
          editId: id,
          kind: { tag: 'Undo' },
          summary: `Undo #${editId}`,
          actorLabel: 'ann',
          targetIds: e.targetIds,
          sessionId: provenance,
        });
        e.undoneBy = id;
        undone.push(editId);
      },
    },
    procedures: { undoBeforeState: async () => ({ tag: 'None' }) },
  };
  /** An agent write: resolve through the wrapper (as every write tool does), then journal. */
  const write = (tag: string, target: string) => {
    rows.push({
      editId: BigInt(rows.length + 1),
      kind: { tag },
      summary: `${tag} ${target}`,
      actorLabel: 'ann',
      targetIds: [target],
      sessionId: provenance,
    });
  };
  return { core, undone, write, groupCalls };
}

function agentUndoTools(rows: Row[], opts: { freshCore?: boolean } = {}) {
  const j = journalCore(rows);
  // freshCore: a new connection object over the same database on every resolve
  // (pool eviction, reconnect, project round-trip).
  const resolver = withEditProvenance(async () => ({ core: opts.freshCore ? { ...j.core } : j.core }) as any, 'turbot');
  const tools = byName(
    createTwinTools({} as any, { resolveCallerConnections: resolver, agentUndo: { agentName: 'turbot' } }),
  );
  /** One chat turn: a fresh AgentCallContext, as streamChatReply makes. */
  const turn = <T>(session: bigint, fn: () => Promise<T>) => runInAgentContext({ sessionId: session, presenceId: null }, fn);
  const agentWrite = async (tag: string, target: string) => {
    await resolver();
    j.write(tag, target);
  };
  return { ...j, tools, turn, agentWrite, resolverOnly: resolver };
}

const human = (editId: bigint, target: string): Row => ({
  editId,
  kind: { tag: 'TwinMoved' },
  summary: `moved ${target}`,
  actorLabel: 'ann',
  targetIds: [target],
});

describe('agent undo tools', () => {
  it('are not registered unless the agent opts in', () => {
    const names = createTwinTools(fakeProject('t')).map((t) => t.name);
    expect(names).not.toContain('undo_edit');
    expect(names).not.toContain('undo_last_turn');
    // Opting in adds exactly the two undo tools and nothing else.
    const optedIn = createTwinTools(fakeProject('t'), { agentUndo: { agentName: 'Turbot' } }).map((t) => t.name);
    expect(optedIn.filter((n) => !names.includes(n)).sort()).toEqual(['undo_edit', 'undo_last_turn']);
  });

  it("undo_edit refuses a row without this chat's provenance and undoes its own", async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-02')); // #2, this chat
    await a.turn(8n, () => a.agentWrite('PropertyChanged', 'tank-03')); // #3, another chat

    for (const id of ['1', '3']) {
      const out = await a.turn(7n, () => a.tools.undo_edit.invoke({ editId: id }));
      expect(out).toMatch(/^Refused: .*not made by me in this chat/);
      expect(out).toContain('/project/<id>/history');
    }
    expect(a.undone).toEqual([]);

    expect(await a.turn(7n, () => a.tools.undo_edit.invoke({ editId: '2' }))).toMatch(/^Undone edit #2/);
    expect(a.undone).toEqual([2n]);
  });

  it('undo_last_turn after a move then a relationship link reports neither as undone', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    await a.turn(7n, async () => {
      await a.agentWrite('TwinMoved', 'pump-01');
    }); // earlier turn, #2
    await a.turn(7n, async () => {
      // last writing turn
      await a.agentWrite('TwinMoved', 'pump-01'); // #3
      await a.agentWrite('RelationshipChanged', 'pump-01'); // #4
    });

    const out = JSON.parse(await a.turn(7n, () => a.tools.undo_last_turn.invoke({})));
    expect(out.undone).toEqual([]);
    expect(out.notUndoable.map((r: any) => r.editId)).toEqual(['4']);
    expect(out.blocked.map((r: any) => r.editId)).toEqual(['3']); // only the last turn's rows
    expect(out.blocked[0].reason).toMatch(/EditConflict: edit #4 \(RelationshipChanged/);
    expect(out.history).toContain('History page');
    expect(a.undone).toEqual([]);
  });

  it('undo_last_turn undoes newest-first, scoped to this chat, and never redoes', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    await a.turn(7n, async () => {
      // Different twins: on ONE twin the first Undo row is itself a later live
      // edit, so the server's conflict rule blocks the older one (2c lifts that).
      await a.agentWrite('TwinMoved', 'valve-02'); // #2
      await a.agentWrite('PropertyChanged', 'valve-04'); // #3
    });
    await a.turn(8n, () => a.agentWrite('TwinMoved', 'tank-03')); // #4, a concurrent chat

    const out = JSON.parse(await a.turn(7n, () => a.tools.undo_last_turn.invoke({})));
    expect(out.undone.map((r: any) => r.editId)).toEqual(['3', '2']);
    expect(a.undone).toEqual([3n, 2n]);
    // The undo did not become "the last turn": asking again finds nothing, and redoes nothing.
    expect(await a.turn(7n, () => a.tools.undo_last_turn.invoke({}))).toMatch(/^Nothing left to undo/);
    expect(a.undone).toEqual([3n, 2n]);
  });

  it('undo_last_turn still finds the last WRITING turn after a turn that journaled nothing', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-02')); // #2
    await a.turn(7n, async () => {
      await a.agentWrite('TwinMoved', 'valve-03');
    }); // #3
    // Resolved the write connection but journaled nothing (rejected reducer, cancelled confirm).
    await a.turn(7n, async () => {
      await a.resolverOnly();
    });
    await a.turn(7n, async () => {
      await a.resolverOnly();
    });

    const out = JSON.parse(await a.turn(7n, () => a.tools.undo_last_turn.invoke({})));
    expect(out.undone.map((r: any) => r.editId)).toEqual(['3']);
    expect(a.undone).toEqual([3n]);
  });

  it('undo_last_turn survives a new connection object over the same database', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')], { freshCore: true });
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-02')); // #2
    const out = JSON.parse(await a.turn(7n, () => a.tools.undo_last_turn.invoke({})));
    expect(out.undone.map((r: any) => r.editId)).toEqual(['2']);
  });

  it('a write after an undo in the same turn opens a fresh group and is what the next undo_last_turn takes back', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-02')); // #2, the turn's group
    await a.turn(7n, async () => {
      await a.tools.undo_last_turn.invoke({}); // Undo #3
      await a.agentWrite('TwinMoved', 'valve-03'); // #4: not in #2's undone group
    });
    expect(a.groupCalls).toEqual([true, true]);
    const out = JSON.parse(await a.turn(7n, () => a.tools.undo_last_turn.invoke({})));
    expect(out.undone.map((r: any) => r.editId)).toEqual(['4']);
    expect(a.undone).toEqual([2n, 4n]);
  });

  it('opens one edit group per writing turn, none for an undo turn', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    await a.turn(7n, async () => {
      await a.agentWrite('TwinMoved', 'valve-02');
      await a.agentWrite('PropertyChanged', 'valve-02');
    });
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-03'));
    expect(a.groupCalls).toEqual([true, true]);
    await a.turn(7n, () => a.tools.undo_last_turn.invoke({}));
    expect(a.groupCalls).toEqual([true, true]);
  });

  it('asks a core module without set_edit_group only once, and the write still goes through', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    let asked = 0;
    a.core.reducers.setEditGroup = async () => {
      asked++;
      throw new Error('no such reducer');
    };
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-02'));
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-03'));
    expect(asked).toBe(1);
    expect(a.undone).toEqual([]);
    expect(JSON.parse(await a.turn(7n, () => a.tools.undo_last_turn.invoke({}))).undone.map((r: any) => r.editId)).toEqual([
      '3',
    ]);
  });

  it('undo_last_turn refuses when the last writing turn was in another project', async () => {
    const at = (us: bigint) => ({ microsSinceUnixEpoch: us });
    const projA = journalCore([{ ...human(1n, 'pump-01'), at: at(100n) }]);
    const projB = journalCore([{ ...human(1n, 'pump-01'), at: at(200n) }]);
    let current = projA;
    const resolver = withEditProvenance(async () => ({ core: current.core }) as any, 'turbot');
    const tools = byName(
      createTwinTools({} as any, { resolveCallerConnections: resolver, agentUndo: { agentName: 'turbot' } }),
    );
    const turn = <T>(fn: () => Promise<T>) => runInAgentContext({ sessionId: 7n, presenceId: null }, fn);

    await turn(async () => {
      await resolver();
      projA.write('TwinMoved', 'pump-01');
    });
    current = projB; // edit id #1 exists there too, but it is another database
    const out = await turn(() => tools.undo_last_turn.invoke({}));
    expect(out).toMatch(/different project/);
    expect(projB.undone).toEqual([]);
  });

  it('undo_last_turn refuses when the watermark row was trimmed off the live journal', async () => {
    const rows = [human(1n, 'pump-01')];
    const a = agentUndoTools(rows);
    await a.turn(7n, () => a.agentWrite('TwinMoved', 'valve-02')); // watermark #1, writes #2
    rows.splice(0, 1); // the core module's cap trimmed #1
    const out = await a.turn(7n, () => a.tools.undo_last_turn.invoke({}));
    expect(out).toMatch(/older than the edit history this project keeps/);
    expect(a.undone).toEqual([]);
  });

  it('undo_last_turn with no recorded turn points to History', async () => {
    const a = agentUndoTools([human(1n, 'pump-01')]);
    const out = await a.turn(9n, () => a.tools.undo_last_turn.invoke({}));
    expect(out).toContain('/project/<id>/history');
    expect(a.undone).toEqual([]);
  });
});

/** A telemetry, simulator or connector connection: its own journal and edit ids, the
 *  `undo_edit` procedure with the same conflict rule, and the provenance and
 *  group reducers (`reducers: false` = a module without them). */
function journalModule(rows: Row[], opts: { reducers?: boolean } = {}) {
  let provenance: string | undefined;
  const undone: bigint[] = [];
  const groupCalls: boolean[] = [];
  const conn = {
    db: { edit_journal: { iter: () => rows } },
    reducers:
      opts.reducers === false
        ? {}
        : {
            setEditProvenance: async (a: { provenance: string }) => {
              provenance = a.provenance;
            },
            setEditGroup: async (a: { open: boolean }) => {
              groupCalls.push(a.open);
            },
          },
    procedures: {
      undoEdit: async ({ editId }: { editId: bigint }) => {
        const e = rows.find((r) => r.editId === editId)!;
        const c = rows.find(
          (r) => r.editId > editId && r.undoneBy == null && r.targetIds.some((t) => e.targetIds.includes(t)),
        );
        if (c)
          throw `EditConflict: edit #${c.editId} (${c.kind.tag} by ${c.actorLabel}) changed the same target after edit #${editId}: undo that edit first.`;
        const id = BigInt(rows.length + 1);
        rows.push({
          editId: id,
          kind: { tag: 'Undo' },
          summary: `Undo #${editId}`,
          actorLabel: 'ann',
          targetIds: e.targetIds,
          sessionId: provenance,
        });
        e.undoneBy = id;
        undone.push(editId);
        return id;
      },
    },
  };
  let clock = 0n;
  const write = (tag: string, target: string, by: string | null | undefined = provenance) => {
    rows.push({
      editId: BigInt(rows.length + 1),
      kind: { tag },
      summary: `${tag} ${target}`,
      actorLabel: 'ann',
      targetIds: [target],
      sessionId: by ?? undefined,
      at: { microsSinceUnixEpoch: (clock += 10n) },
    });
  };
  return { conn, undone, groupCalls, write, provenance: () => provenance };
}

describe('agent turns across modules', () => {
  /** Core, telemetry, the simulator and the connector, each its own journal; `at` orders the writes across them. */
  function project(opts: { simulatorReducers?: boolean } = {}) {
    const core = journalCore([human(1n, 'pump-01')]);
    const telemetry = journalModule([]);
    const simulator = journalModule([], { reducers: opts.simulatorReducers });
    const connector = journalModule([]);
    const conns = { core: core.core, telemetry: telemetry.conn, simulator: simulator.conn, connector: connector.conn };
    const resolver = withEditProvenance(async () => conns as any, 'turbot');
    const tools = byName(
      createTwinTools({} as any, { resolveCallerConnections: resolver, agentUndo: { agentName: 'turbot' } }),
    );
    const turn = <T>(fn: () => Promise<T>) => runInAgentContext({ sessionId: 7n, presenceId: null }, fn);
    return { core, telemetry, simulator, connector, resolver, tools, turn };
  }
  it('declares provenance and opens the turn group on every connected module once per turn', async () => {
    const p = project();
    await p.turn(async () => {
      await p.resolver();
      await p.resolver();
    });
    await p.turn(() => p.resolver());
    expect([p.core.groupCalls, p.telemetry.groupCalls, p.simulator.groupCalls, p.connector.groupCalls]).toEqual([
      [true, true],
      [true, true],
      [true, true],
      [true, true],
    ]);
    expect(p.telemetry.provenance()).toBe('agent:turbot:7');
    expect(p.simulator.provenance()).toBe('agent:turbot:7');
    expect(p.connector.provenance()).toBe('agent:turbot:7');
  });

  it('a module without the reducers keeps single rows and no session, and the turn still writes', async () => {
    const p = project({ simulatorReducers: false });
    await p.turn(async () => {
      await p.resolver();
      p.simulator.write('SimUnitChanged', 'sim_unit:truck-1');
    });
    expect(p.simulator.groupCalls).toEqual([]);
    expect(p.simulator.provenance()).toBeUndefined();
    expect(p.telemetry.groupCalls).toEqual([true]);
  });

  it('undo_last_turn undoes every module the turn wrote, the module written last first', async () => {
    const p = project();
    await p.turn(async () => {
      await p.resolver();
      p.core.write('TwinCreated', 'truck-1');
      p.simulator.write('SimUnitChanged', 'sim_unit:truck-1'); // at 10
      p.telemetry.write('StreamChanged', 'stream:Double:4'); // at 10, then the later write
      p.telemetry.write('AlertRuleChanged', 'alert_rule:2'); // at 20: telemetry was written last
    });
    // The core rows carry no `at` in this fake, so core sorts after the others.
    const out = JSON.parse(await p.turn(() => p.tools.undo_last_turn.invoke({})));
    expect(out.complete).toBe(true);
    expect(out.summary).toBe('telemetry edits undone; simulator edits undone; twin edits undone');
    expect(out.undone.map((r: any) => `${r.module}:${r.editId}`)).toEqual([
      'telemetry:2',
      'telemetry:1',
      'simulator:1',
      'core:2',
    ]);
    expect([p.core.undone, p.telemetry.undone, p.simulator.undone]).toEqual([[2n], [2n, 1n], [1n]]);
    expect(out.history).toBeUndefined();
  });

  it('undo_last_turn undoes the connector part and refuses a credential change it cannot undo', async () => {
    const p = project();
    await p.turn(async () => {
      await p.resolver();
      p.connector.write('ConnectorChanged', 'connector_config:3');
    });
    const out = JSON.parse(await p.turn(() => p.tools.undo_last_turn.invoke({})));
    expect(out.summary).toBe('connector edits undone');
    expect(p.connector.undone).toEqual([1n]);

    const q = project();
    await q.turn(async () => {
      await q.resolver();
      q.connector.write('ConnectorChanged', 'connector_config:3');
      q.connector.write('ConnectorChanged', 'connector_secret:3');
    });
    // The fake names one target per row; the credential row is refused by kind.
    const r = q.connector.conn.db.edit_journal.iter()[1] as any;
    r.targetKind = 'connector_secret';
    const out2 = JSON.parse(await q.turn(() => q.tools.undo_last_turn.invoke({})));
    expect(out2.notUndoable.map((x: any) => `${x.module}:${x.editId}`)).toEqual(['connector:2']);
    expect(out2.complete).toBe(false);
  });

  it('a part refused by a later edit stays undoable from History and is never reported as done', async () => {
    const p = project();
    await p.turn(async () => {
      await p.resolver();
      p.core.write('TwinCreated', 'truck-1');
      p.telemetry.write('StreamChanged', 'stream:Double:4');
      p.simulator.write('SimUnitChanged', 'sim_unit:truck-1');
    });
    p.telemetry.write('StreamChanged', 'stream:Double:4', null); // the user renamed it since
    const out = JSON.parse(await p.turn(() => p.tools.undo_last_turn.invoke({})));
    expect(out.complete).toBe(false);
    const parts = out.summary.split('; ');
    expect(parts).toHaveLength(3);
    expect(parts).toContain('simulator edits undone');
    expect(parts).toContain('twin edits undone');
    expect(parts.find((x: string) => x.startsWith('telemetry'))).toMatch(
      /^telemetry edits refused: EditConflict: edit #2 \(StreamChanged/,
    );
    expect(out.blocked.map((r: any) => `${r.module}:${r.editId}`)).toEqual(['telemetry:1']);
    expect(out.history).toContain('/project/<id>/history');
    expect([p.core.undone, p.telemetry.undone, p.simulator.undone]).toEqual([[2n], [], [1n]]);
  });

  it('a module the turn did not write is not reported, and an unreachable one is named', async () => {
    const p = project();
    await p.turn(async () => {
      await p.resolver();
      p.core.write('TwinMoved', 'pump-01');
    });
    const out = JSON.parse(await p.turn(() => p.tools.undo_last_turn.invoke({})));
    expect(out.summary).toBe('twin edits undone');
    // The telemetry connection is gone by the next undo: its part cannot be checked.
    const q = project();
    await q.turn(async () => {
      await q.resolver();
      q.core.write('TwinMoved', 'pump-01');
    });
    (q.telemetry.conn as any).db = {};
    const out2 = JSON.parse(await q.turn(() => q.tools.undo_last_turn.invoke({})));
    expect(out2.complete).toBe(false);
    expect(out2.summary).toBe('twin edits undone; telemetry edits: not checked, that module is not connected now');
  });
});
