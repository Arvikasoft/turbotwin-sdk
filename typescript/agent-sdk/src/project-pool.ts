/**
 * ProjectConnectionPool — the project plane of the org-wide Turbot agent.
 *
 * The org plane (mp/agents/org) lives on Turbot's own shared ConnectionManager.
 * Project data (`{org}-{project}-core`/`-telemetry`) belongs to whichever USER
 * is asking, scoped to THEIR permissions — so we hold one ConnectionManager per
 * *present* user, authed with that user's relayed token (the same WS model the
 * MCP uses for a single human, multiplied per user). A single shared manager
 * can't do this: `connectModule` builds every socket from `config.stdbToken`
 * (via `withTokenProvider`, resolved per attempt), so one manager = one identity
 * = one active project.
 *
 * `acquire()` is the whole API: get-or-create the caller's manager, point it at
 * their current project (`switchModules` when they navigate), refresh the token
 * (`updateToken`) — all reusing existing, battle-tested ConnectionManager paths.
 *
 * A second pool (never the one holding project connections: one entry per
 * user, so a `{ core: '', memory }` acquire would switch their project away)
 * holds each asker's own connection to the memory module: the module shows a
 * person's user notes only to that person's identity.
 *
 * Name the core tables a pool subscribes (`coreTables`, default every one): one
 * entry holds a copy of those tables in the agent's heap, so a pool whose callers
 * only call reducers or read `module_user` should not subscribe a whole project.
 *
 * Bounded by a max-users LRU and an idle TTL: a `coreTables: 'all'` pool costs up
 * to maxUsers × project size. Subscribe NARROW in the tools (never SELECT *).
 */
// One requester's full core subscription can fill a small agent's heap. The Turbot
// package's pool-tables test makes each of its pools name its coreTables, and none
// subscribe 'all'. Caller-scoped reads fetch their rows per call with one-off
// queries instead (@turbotwin/sdk one-off-reads.ts).
import { ConnectionManager, type SdkConfig, type SpacetimeConnections } from '@turbotwin/sdk';

/** Project module db names for one user's active project. */
export interface ProjectModules {
  /** `''` with `memory` set: a memory-only manager. */
  core: string;
  telemetry?: string;
  simulator?: string;
  connector?: string;
  /** The memory module (`{org}-agents`), connected with no table batch: the caller subscribes what it reads. */
  memory?: string;
}

/** The slice of ConnectionManager the pool drives (injectable for tests). */
export interface ManagerLike {
  connect(): Promise<SpacetimeConnections>;
  getConnections(): SpacetimeConnections | null;
  /** Stores a rotated token for the next (re)connect; a live socket stays up. */
  updateToken(token: string): Promise<void>;
  switchModules(map: Record<string, string>): Promise<void>;
  disconnect(): void;
}

export interface ProjectPoolOptions {
  /** SpacetimeDB server URI (same for every user). */
  stdbUri: string;
  /**
   * The core tables each entry subscribes: the tables its callers read from the
   * cache, `[]` for reducer calls only. A list makes the pool core-only: it
   * opens telemetry, the simulator and the connector only with their own
   * `*Tables` list. `'all'` (the default) subscribes every table of every
   * project module, for callers that read any table.
   */
  coreTables?: string[] | 'all';
  /**
   * With a `coreTables` list: open the telemetry module the acquire names and
   * subscribe these tables (`[]` for reducer calls only). Unset = no telemetry.
   */
  telemetryTables?: string[];
  /** As `telemetryTables`, for the simulator module. */
  simulatorTables?: string[];
  /** As `telemetryTables`, for the connector module. */
  connectorTables?: string[];
  /** Max concurrent per-user managers; LRU-evict beyond this. Default 50. */
  maxUsers?: number;
  /** Evict a user's manager after this long idle. Default 10 min. */
  idleTtlMs?: number;
  logger?: { info(m: string): void; warn(m: string): void };
  /** Override manager construction (tests). Defaults to real ConnectionManager. */
  managerFactory?: (config: SdkConfig) => ManagerLike;
}

interface Entry {
  manager: ManagerLike;
  /** The databases the manager points at, per module (see `moduleMap`); a change ⇒ switchModules. */
  open: Record<string, string>;
  token: string;
  lastUsed: number;
}

const DEFAULT_MAX_USERS = 50;
const DEFAULT_IDLE_TTL_MS = 10 * 60 * 1000;
const SWEEP_MS = 60 * 1000;

export class ProjectConnectionPool {
  private readonly opts: Required<Pick<ProjectPoolOptions, 'stdbUri' | 'coreTables' | 'maxUsers' | 'idleTtlMs'>> &
    ProjectPoolOptions;
  private readonly entries = new Map<string, Entry>();
  /** Per-user serialization tail so two acquire()s can't race a switch. */
  private readonly tails = new Map<string, Promise<unknown>>();
  private sweepTimer: ReturnType<typeof setInterval> | null = null;
  /** Set by stop(): an acquire still connecting then tears its manager down instead of orphaning it. */
  private stopped = false;
  private now: () => number;

  constructor(options: ProjectPoolOptions) {
    this.opts = {
      ...options,
      coreTables: options.coreTables ?? 'all',
      maxUsers: options.maxUsers ?? DEFAULT_MAX_USERS,
      idleTtlMs: options.idleTtlMs ?? DEFAULT_IDLE_TTL_MS,
    };
    // Date.now is fine at runtime; tests inject via setClock to stay deterministic.
    this.now = () => Date.now();
    this.sweepTimer = setInterval(() => this.sweep(), SWEEP_MS);
    this.sweepTimer.unref?.();
  }

  /** Test seam: deterministic clock. */
  setClock(now: () => number): void {
    this.now = now;
  }

  /**
   * Get the caller's project connections, authed as that user, pointed at
   * `modules`. Creates the manager on first use, `switchModules` when the user
   * changed project or the project's modules changed (one deployed since),
   * `updateToken` when the relayed token rotated. Serialized per user.
   */
  async acquire(userHex: string, modules: ProjectModules, token: string): Promise<SpacetimeConnections> {
    return this.withUserLock(userHex, async () => {
      if (this.stopped) throw new Error('[project-pool] stopped');
      const existing = this.entries.get(userHex);
      if (existing) {
        if (existing.token !== token) {
          // A rotation does not reconnect: updateToken keeps a live socket.
          await existing.manager.updateToken(token);
          existing.token = token;
        }
        // Only what changed: a module deployed since must not redial the core.
        const next = this.moduleMap(modules, existing.open);
        const changed = Object.entries(next).filter(([m, db]) => db !== existing.open[m]);
        if (changed.length) {
          await existing.manager.switchModules(Object.fromEntries(changed));
          existing.open = next;
        }
        existing.lastUsed = this.now();
        return this.connectionsOf(existing.manager);
      }

      // New user → make room, then connect.
      this.evictLruIfFull(userHex);
      const manager = this.makeManager(modules, token);
      let connections;
      try {
        connections = await manager.connect();
      } catch (err) {
        // A failed connect() still leaves per-module auto-reconnect loops
        // running inside the manager — and since no entry is inserted, nothing
        // could ever evict it. Orphans would retry a dying relayed token forever
        // and hit the gateway's websocket-token rate limit. Tear the manager
        // down before propagating.
        try {
          manager.disconnect();
        } catch {
          /* already torn down */
        }
        this.opts.logger?.warn(
          `[project-pool] connect failed for user=${userHex.slice(0, 12)} project=${modules.core || modules.memory} — manager torn down: ${err}`,
        );
        throw err;
      }
      if (this.stopped) {
        manager.disconnect();
        throw new Error('[project-pool] stopped');
      }
      this.entries.set(userHex, { manager, open: this.moduleMap(modules), token, lastUsed: this.now() });
      this.opts.logger?.info(
        `[project-pool] connected user=${userHex.slice(0, 12)} project=${modules.core || modules.memory} (${this.entries.size}/${this.opts.maxUsers})`,
      );
      return connections;
    });
  }

  /** Disconnect + drop one user's manager (e.g. user went offline). */
  evict(userHex: string): void {
    const e = this.entries.get(userHex);
    if (!e) return;
    try {
      e.manager.disconnect();
    } catch {
      /* already torn down */
    }
    this.entries.delete(userHex);
    this.tails.delete(userHex);
  }

  /** Tear down every manager + stop the sweep. */
  stop(): void {
    this.stopped = true;
    if (this.sweepTimer) {
      clearInterval(this.sweepTimer);
      this.sweepTimer = null;
    }
    for (const userHex of [...this.entries.keys()]) this.evict(userHex);
  }

  get size(): number {
    return this.entries.size;
  }

  /** Run the idle sweep immediately (the constructor also runs it on a timer). */
  sweepNow(): void {
    this.sweep();
  }

  // ── internals ────────────────────────────────────────────────────────────

  private connectionsOf(manager: ManagerLike): SpacetimeConnections {
    const c = manager.getConnections();
    if (!c) throw new Error('[project-pool] manager has no connections');
    return c;
  }

  /**
   * The database of each project module this pool opens for `modules`. A module
   * that `open` (the entry's last map) has and `modules` does not gets `''`:
   * switchModules closes it, where a module it is not given stays connected to
   * the last project's database.
   */
  private moduleMap(modules: ProjectModules, open: Record<string, string> = {}): Record<string, string> {
    const map: Record<string, string> = { core: modules.core };
    const all = this.opts.coreTables === 'all';
    const { telemetryTables, simulatorTables, connectorTables } = this.opts;
    const optional = { telemetry: telemetryTables, simulator: simulatorTables, connector: connectorTables };
    for (const m of ['telemetry', 'simulator', 'connector'] as const) {
      if (!all && !optional[m]) continue;
      const db = modules[m];
      if (db) map[m] = db;
      else if (open[m]) map[m] = '';
    }
    return map;
  }

  private makeManager(modules: ProjectModules, token: string): ManagerLike {
    const { coreTables, telemetryTables, simulatorTables, connectorTables } = this.opts;
    const all = coreTables === 'all';
    const config: SdkConfig = {
      stdbUri: this.opts.stdbUri,
      stdbToken: token,
      stdbCoreModule: modules.core,
      stdbCoreTables: all ? undefined : coreTables,
      stdbTelemetryModule: all || telemetryTables ? (modules.telemetry ?? '') : '',
      stdbTelemetryTables: all ? undefined : telemetryTables,
      // org plane stays on Turbot's shared manager — never duplicated per user,
      // except the asker's own memory connection (their user notes).
      stdbMemoryModule: modules.memory ?? '',
      stdbMemoryTables: modules.memory ? [] : undefined,
      stdbMultiplayerModule: '',
      stdbSimulatorModule: all || simulatorTables ? modules.simulator : undefined,
      stdbSimulatorTables: all ? undefined : simulatorTables,
      stdbConnectorModule: all || connectorTables ? modules.connector : undefined,
      stdbConnectorTables: all ? undefined : connectorTables,
    };
    return this.opts.managerFactory
      ? this.opts.managerFactory(config)
      : (new ConnectionManager(config) as unknown as ManagerLike);
  }

  /** Evict the least-recently-used entry if at capacity (skipping the incoming user). */
  private evictLruIfFull(incoming: string): void {
    if (this.entries.size < this.opts.maxUsers) return;
    let oldestKey: string | null = null;
    let oldest = Infinity;
    for (const [key, e] of this.entries) {
      if (key === incoming) continue;
      if (e.lastUsed < oldest) {
        oldest = e.lastUsed;
        oldestKey = key;
      }
    }
    if (oldestKey) {
      this.opts.logger?.warn(`[project-pool] LRU-evicting ${oldestKey.slice(0, 12)} (at capacity)`);
      this.evict(oldestKey);
    }
  }

  private sweep(): void {
    const cutoff = this.now() - this.opts.idleTtlMs;
    for (const [key, e] of [...this.entries]) {
      if (e.lastUsed < cutoff) {
        this.opts.logger?.info(`[project-pool] idle-evicting ${key.slice(0, 12)}`);
        this.evict(key);
      }
    }
  }

  /** Serialize calls per user; the stored tail never rejects so the chain survives errors. */
  private withUserLock<T>(key: string, fn: () => Promise<T>): Promise<T> {
    const prev = this.tails.get(key) ?? Promise.resolve();
    const run = prev.then(fn, fn);
    this.tails.set(
      key,
      run.then(
        () => undefined,
        () => undefined,
      ),
    );
    return run;
  }
}
