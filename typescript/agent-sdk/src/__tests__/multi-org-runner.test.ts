/**
 * Contract: one process runs one AgentRunner per org, side by side, with no state
 * shared across orgs (`ownsProcess: false`). Two orgs whose ids collide on
 * purpose: the same agent name, chat session 1n in both, service id 1 in both.
 *
 * The fake is the connection layer only: ConnectionManager hands out a fake
 * SpacetimeConnections per org and keeps each instance's reconnect handler. The
 * real multiplayer.js, user-tokens.js, edit-provenance.js, ServiceRuntime and
 * HealthServer run. Every fake reducer call lands in one journal tagged by org.
 */
import { describe, test, expect, vi, beforeEach, afterEach } from 'vite-plus/test';
import type { StructuredToolInterface } from '@langchain/core/tools';

vi.mock('../responses-model.js', () => ({
  ResponsesChatModel: class {
    bindTools() {
      return { invoke: vi.fn() };
    }
  },
}));

type Id = { hex: string; isEqual(o: Id): boolean; toHexString(): string };
type Handler = (...args: any[]) => void;

const fake = vi.hoisted(() => ({
  journal: [] as Array<{ org: string; db: string; reducer: string; args: any }>,
  /** Connections per org module name (`{org}-org`), built by each test. */
  orgs: new Map<string, any>(),
  managers: [] as Array<{ org: string; disconnects: number; reconnect: ((m: string) => Promise<void>) | null }>,
}));

vi.mock('@turbotwin/sdk', async (importOriginal) => ({
  ...(await importOriginal<typeof import('@turbotwin/sdk')>()),
  ConnectionManager: class {
    org: string;
    disconnects = 0;
    reconnect: ((m: string) => Promise<void>) | null = null;
    constructor(cfg: { stdbOrgModule: string }) {
      this.org = cfg.stdbOrgModule;
      fake.managers.push(this);
    }
    onReconnect(h: (m: string) => Promise<void>) {
      this.reconnect = h;
    }
    registerExternalModule() {}
    async connect() {
      return fake.orgs.get(this.org);
    }
    disconnect() {
      this.disconnects++;
    }
    hasFatalError() {
      return false;
    }
    downForMs() {
      return 0;
    }
    getStatus() {
      return {};
    }
    isModuleConnected() {
      return true;
    }
    manualReconnect() {}
    // No module_deployment in the cache: start() opens the configured telemetry.
    isTableCached() {
      return false;
    }
    async switchModules() {}
  },
}));

import { AgentRunner } from '../agent-runner.js';
import { BaseAgent, runInAgentContext } from '../base-agent.js';
import { getAgentPresenceId } from '../multiplayer.js';
import { getCallerToken, getUserTokenManager } from '../user-tokens.js';
import { agentEditProvenance, lastTurnWatermark, withEditProvenance } from '../tools/edit-provenance.js';

const id = (hex: string): Id => ({ hex, isEqual: (o) => o?.hex === hex, toHexString: () => hex });
const USER = id('user');
const NAME = 'Turbot';

/** A table with iter, the insert/update/delete handlers, and a way to fire them. */
function table(rows: any[] = []) {
  const on = { insert: [] as Handler[], update: [] as Handler[], delete: [] as Handler[] };
  return {
    rows,
    on,
    iter: () => rows,
    onInsert: (h: Handler) => on.insert.push(h),
    onUpdate: (h: Handler) => on.update.push(h),
    onDelete: (h: Handler) => on.delete.push(h),
    removeOnInsert: (h: Handler) => on.insert.splice(on.insert.indexOf(h) >>> 0, 1),
    removeOnUpdate: (h: Handler) => on.update.splice(on.update.indexOf(h) >>> 0, 1),
    removeOnDelete: (h: Handler) => on.delete.splice(on.delete.indexOf(h) >>> 0, 1),
    insert(row: any) {
      rows.push(row);
      for (const h of [...on.insert]) h({}, row);
    },
  };
}

/** Any table name: tables a test names are real fakes, the rest stay empty. */
function db(named: Record<string, ReturnType<typeof table>>) {
  return new Proxy(named, { get: (t, k: string) => (t[k] ??= table()) });
}

function reducers(org: string, dbName: string, special: Record<string, (args: any) => unknown> = {}) {
  return new Proxy(
    {},
    {
      get: (_t, reducer: string) => (args: any) => {
        fake.journal.push({ org, db: dbName, reducer, args });
        return Promise.resolve(special[reducer]?.(args));
      },
    },
  );
}

/** One org's connections: presence `presenceId`, journal rows up to `topEdit`. */
function makeOrg(org: string, presenceId: bigint, topEdit: bigint) {
  const me = id(`${org}-service`);
  const socket = id(`${org}-socket`);
  const mpDb = db({
    presence_state: table(),
    presence_client: table(),
    my_chat_messages: table(),
    my_user_token_grants: table(),
  });
  const multiplayer: any = {
    identity: me,
    connectionId: socket,
    db: mpDb,
    subscriptionBuilder: () => ({ onError: () => ({ subscribe: () => {} }) }),
    reducers: reducers(org, 'mp', {
      registerPresence: (a) => {
        const row = mpDb.presence_state.rows.find((p: any) => p.presenceId === presenceId);
        if (row) return;
        mpDb.presence_state.insert({
          presenceId,
          userIdentity: me,
          displayName: a.displayName,
          isConnected: true,
          actorType: { tag: 'Agent' },
        });
      },
      // The relay: a client of this org answers with this org's token.
      requestUserToken: (a) =>
        mpDb.my_user_token_grants.insert({
          userIdentity: a.userIdentity,
          audience: a.audience,
          accessToken: `token-${org}`,
          expiresAtMs: Date.now() + 3_600_000,
        }),
    }),
  };
  const journalRows = [
    { editId: topEdit, at: { microsSinceUnixEpoch: topEdit * 1000n }, sessionId: '', kind: { tag: 'Set' } },
  ];
  const connections: any = {
    org: { db: db({}), reducers: reducers(org, 'org') },
    multiplayer,
    core: { db: db({ edit_journal: table(journalRows) }), reducers: reducers(org, 'core') },
    telemetry: { db: db({}), reducers: reducers(org, 'telemetry') },
  };
  fake.orgs.set(`${org}-org`, connections);
  return { org, connections, mpDb, presenceId };
}

/** The test agent: no LLM. A chat turn reads its presence, the caller's token, writes once, resolves a write connection. */
class OrgAgent extends BaseAgent {
  turns: Array<{ presenceId: bigint | null; token: string | null }> = [];
  started = 0;
  private unsubscribe: (() => void) | null = null;
  protected getSystemPrompt() {
    return '';
  }
  protected getTools(): StructuredToolInterface[] {
    return [];
  }
  async start() {
    this.started++;
    this.running = true;
    this.unsubscribe = this.subscribeToChatMessages();
  }
  async stop() {
    this.unsubscribe?.();
    this.unsubscribe = null;
    this.running = false;
  }
  protected async onChatMessage(sessionId: bigint) {
    const presenceId = getAgentPresenceId();
    const token = await getCallerToken('turbot:project', 1_000);
    await this.connections.multiplayer.reducers.sendChatMessage({ presenceId, sessionId, content: 'ok' } as never);
    await withEditProvenance(async () => this.connections, NAME)();
    this.turns.push({ presenceId, token });
  }
}

function makeRunner(o: ReturnType<typeof makeOrg>, onYield?: (r: string) => void, logLevel = 'error') {
  let agent!: OrgAgent;
  const runner = new AgentRunner(
    {
      stdbUri: 'ws://localhost:3000',
      stdbToken: `${o.org}-token`,
      serviceName: NAME,
      serviceId: 1,
      projectId: 'p',
      org: o.org,
      openaiApiKey: 'sk-test',
      logLevel,
      modules: {
        core: `${o.org}-p-core`,
        telemetry: `${o.org}-p-telemetry`,
        org: `${o.org}-org`,
        multiplayer: `${o.org}-mp`,
      },
    },
    { ownsProcess: false, onYield },
  );
  runner.register(
    (connections) =>
      (agent = new OrgAgent({ name: NAME, description: 'test', enabled: true, llm: { apiKey: 'sk-test' } }, connections)),
  );
  return { runner, agent: () => agent, manager: () => fake.managers.find((m) => m.org === `${o.org}-org`)! };
}

function chat(o: ReturnType<typeof makeOrg>) {
  o.mpDb.my_chat_messages.insert({
    sessionId: 1n,
    content: 'hello',
    senderIdentity: USER,
    senderName: 'User',
    senderActorType: { tag: 'Player' },
    createdAt: { microsSinceUnixEpoch: BigInt(Date.now()) * 1000n },
  });
}

const entriesSince = (n: number) => fake.journal.slice(n);
const PROCESS_EVENTS = ['SIGINT', 'SIGTERM', 'uncaughtException', 'unhandledRejection'] as const;
const listenerCounts = () => PROCESS_EVENTS.map((e) => process.listenerCount(e));
const resources = (kind: string) => process.getActiveResourcesInfo().filter((r) => r === kind).length;

let exitSpy: ReturnType<typeof vi.spyOn>;
beforeEach(() => {
  fake.journal.length = 0;
  fake.orgs.clear();
  fake.managers.length = 0;
  exitSpy = vi.spyOn(process, 'exit').mockImplementation((() => undefined) as never);
});
afterEach(() => {
  expect(exitSpy).not.toHaveBeenCalled();
  exitSpy.mockRestore();
  vi.useRealTimers();
});

describe('two org runners in one process', () => {
  test('stay apart: process hooks, chat turns, presence, tokens, undo marks, reconnects, stop', async () => {
    const baseListeners = listenerCounts();
    const baseServers = resources('TCPServerWrap');
    const baseTimeouts = resources('Timeout');
    const stdoutWrite = process.stdout.write;
    const stderrWrite = process.stderr.write;

    const A = makeOrg('a', 7n, 5n);
    const B = makeOrg('b', 9n, 8n);
    const ra = makeRunner(A);
    const rb = makeRunner(B);
    await ra.runner.start();
    await rb.runner.start();

    // 1. The process stays the host's: no signal or crash listener, no patched stdio, no port.
    expect(listenerCounts()).toEqual(baseListeners);
    expect(process.stdout.write).toBe(stdoutWrite);
    expect(process.stderr.write).toBe(stderrWrite);
    expect(resources('TCPServerWrap')).toBe(baseServers);
    expect(resources('Timeout'), 'the heartbeats run').toBeGreaterThan(baseTimeouts);

    // 2. A chat row in A: every write goes to org A, as A's presence, with A's token.
    expect(getAgentPresenceId(), 'two runners, no turn: no guess').toBeNull();
    let mark = fake.journal.length;
    chat(A);
    await vi.waitFor(() => expect(ra.agent().turns).toHaveLength(1));
    expect(ra.agent().turns[0]).toEqual({ presenceId: 7n, token: 'token-a' });
    expect(entriesSince(mark).every((e) => e.org === 'a')).toBe(true);
    const tokenRequests = fake.journal.filter((e) => e.reducer === 'requestUserToken');
    expect(tokenRequests.map((e) => [e.org, e.db, e.args.presenceId])).toEqual([['a', 'mp', 7n]]);

    // 3. A turn in B, session 1n as in A: A's undo mark stays A's.
    const prov = agentEditProvenance(NAME, 1n);
    const markIn = (o: typeof A) =>
      runInAgentContext({ sessionId: 1n, presenceId: null, agentConnections: o.connections }, async () =>
        lastTurnWatermark(prov, o.connections),
      );
    expect(await markIn(A)).toEqual({ core: 5n, telemetry: 0n });
    mark = fake.journal.length;
    chat(B);
    await vi.waitFor(() => expect(rb.agent().turns).toHaveLength(1));
    expect(rb.agent().turns[0]).toEqual({ presenceId: 9n, token: 'token-b' });
    expect(entriesSince(mark).every((e) => e.org === 'b')).toBe(true);
    expect(await markIn(A)).toEqual({ core: 5n, telemetry: 0n });
    expect(await markIn(B)).toEqual({ core: 8n, telemetry: 0n });

    // 4. A's multiplayer reconnect rejoins A only.
    mark = fake.journal.length;
    await ra.manager().reconnect!('multiplayer');
    const rejoins = entriesSince(mark).filter((e) => e.reducer === 'registerPresence');
    expect(rejoins.map((e) => e.org)).toEqual(['a']);
    expect(getAgentPresenceId(B.connections)).toBe(9n);
    expect(getAgentPresenceId(A.connections)).toBe(7n);

    // 6. A stops: its connection, token relay and presence go; B's stay and B still answers.
    const tokensA = getUserTokenManager(A.connections) as unknown as { sweepTimer: unknown };
    await ra.runner.stop();
    expect(ra.manager().disconnects).toBe(1);
    expect(rb.manager().disconnects).toBe(0);
    expect(tokensA.sweepTimer).toBeNull();
    expect(getUserTokenManager(A.connections)).not.toBe(tokensA); // the entry was gone: a new one
    getUserTokenManager(A.connections).stop();
    expect(getAgentPresenceId(), 'B is now the only runner').toBe(9n);
    chat(B);
    await vi.waitFor(() => expect(rb.agent().turns).toHaveLength(2));
    expect(rb.agent().turns[1]).toEqual({ presenceId: 9n, token: 'token-b' });

    // 8. Both stopped: no timer of theirs is left.
    await rb.runner.stop();
    expect(getAgentPresenceId()).toBeNull();
    await new Promise((r) => setTimeout(r, 10)); // the start pass's setTimeout(0) and other one-shots
    // At most the baseline: a one-shot timer of the test runner's may have ended meanwhile.
    expect(resources('Timeout')).toBeLessThanOrEqual(baseTimeouts);
    expect(listenerCounts()).toEqual(baseListeners);
  });

  test('every line a runner logs names its org', async () => {
    const lines: string[] = [];
    const log = vi.spyOn(console, 'log').mockImplementation((line: unknown) => void lines.push(String(line)));
    const A = makeOrg('a', 7n, 5n);
    const B = makeOrg('b', 9n, 8n);
    const ra = makeRunner(A, undefined, 'info');
    const rb = makeRunner(B, undefined, 'info');
    await ra.runner.start();
    await rb.runner.start();
    await ra.runner.stop();
    await rb.runner.stop();
    log.mockRestore();
    // The runner's own lines are JSON; the BaseAgent console lines are not (yet) prefixed.
    const messages: string[] = lines.filter((l) => l.startsWith('{')).map((l) => JSON.parse(l).message);
    expect(messages.filter((m) => !/^\[org=[ab]\] /.test(m))).toEqual([]);
    expect(messages).toContain('[org=a] AgentRunner shutdown complete');
    expect(messages).toContain('[org=b] AgentRunner shutdown complete');
  });

  test("A's heartbeat stops with A; B's keeps beating", async () => {
    vi.useFakeTimers();
    const A = makeOrg('a', 7n, 5n);
    const B = makeOrg('b', 9n, 8n);
    const ra = makeRunner(A);
    const rb = makeRunner(B);
    await ra.runner.start();
    await rb.runner.start();
    await ra.runner.stop();

    const mark = fake.journal.length;
    await vi.advanceTimersByTimeAsync(31_000); // two presence beats (15 s)
    const beats = entriesSince(mark).filter((e) => e.reducer === 'heartbeat');
    expect(beats.map((e) => [e.org, e.args.presenceId])).toEqual([
      ['b', 9n],
      ['b', 9n],
    ]);
    await rb.runner.stop();
  });

  test('a newer instance on A stops A only, calls onYield, never exits', async () => {
    const A = makeOrg('a', 7n, 5n);
    const B = makeOrg('b', 9n, 8n);
    const onYield = vi.fn();
    const ra = makeRunner(A, onYield);
    const rb = makeRunner(B);
    await ra.runner.start();
    await rb.runner.start();

    // The watcher's case: another socket joins our presence row.
    A.mpDb.presence_client.insert({ presenceId: 7n, connectionId: id('a-newer-socket') });
    await vi.waitFor(() => expect(onYield).toHaveBeenCalledTimes(1));
    expect(ra.manager().disconnects).toBe(1);
    expect(rb.manager().disconnects).toBe(0);
    expect(getAgentPresenceId(A.connections)).toBeNull();
    expect(getAgentPresenceId(B.connections)).toBe(9n);
    await rb.runner.stop();
  });

  test('a stop() while start() waits for a predecessor leaves no heartbeat, watcher or started agent', async () => {
    vi.useFakeTimers();
    const A = makeOrg('a', 7n, 5n);
    // The old instance's socket is still open on our presence row.
    A.mpDb.presence_state.rows.push({
      presenceId: 7n,
      userIdentity: A.connections.multiplayer.identity,
      displayName: NAME,
      isConnected: true,
      actorType: { tag: 'Agent' },
    });
    A.mpDb.presence_client.rows.push({ presenceId: 7n, connectionId: id('a-old-socket') });
    const ra = makeRunner(A);

    const started = ra.runner.start();
    await vi.advanceTimersByTimeAsync(4_000); // waiting
    await ra.runner.stop();
    await vi.advanceTimersByTimeAsync(2_000); // the next poll sees the stop
    await started;

    const mark = fake.journal.length;
    await vi.advanceTimersByTimeAsync(31_000);
    expect(entriesSince(mark).filter((e) => e.reducer === 'heartbeat')).toEqual([]);
    expect(fake.journal.filter((e) => e.reducer === 'registerPresence')).toEqual([]);
    expect(getAgentPresenceId(A.connections)).toBeNull();
    expect(A.mpDb.presence_client.on.insert).toHaveLength(0); // no duplicate watcher
    expect(ra.agent().started).toBe(0);
  });
});
