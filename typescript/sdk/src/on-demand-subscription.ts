/**
 * A subscription that lives only while its rows are in use.
 *
 * `ensure()` subscribes the queries on the current connection and resolves
 * when the rows are in the client cache. Each call moves the idle deadline;
 * when no call came for `idleMs`, the subscription ends and the cache drops
 * the rows. A reconnect gives a new connection object, so the next `ensure()`
 * subscribes again.
 *
 * Why: a project agent that subscribed the telemetry value tables all day
 * received every reading of every stream, although it reads a value only when
 * someone asks. A container with a constant inbound stream is never idle, and
 * a host that bills idle time at a lower rate then bills the full rate.
 */

/** The slice of a generated DbConnection this needs. */
interface SubscribableConnection {
  subscriptionBuilder(): {
    onApplied(cb: () => void): unknown;
    onError(cb: (...args: unknown[]) => void): unknown;
    subscribe(queries: string[]): { unsubscribe(): void };
  };
}

/** One table to subscribe: its name, or its name with a filter (`SELECT * FROM table WHERE where`). */
export type SubscriptionTable = string | { table: string; where?: string };

/** The table name of an entry. */
export function subscriptionTableName(entry: SubscriptionTable): string {
  return typeof entry === 'string' ? entry : entry.table;
}

/** The subscribe query of an entry. */
export function subscriptionQuery(entry: SubscriptionTable): string {
  if (typeof entry === 'string') return `SELECT * FROM ${entry}`;
  return entry.where ? `SELECT * FROM ${entry.table} WHERE ${entry.where}` : `SELECT * FROM ${entry.table}`;
}

/**
 * What `ensure()` found: the rows are in the cache (`ready`), they did not come within
 * the wait (`timeout`, the subscription stays pending), or there is no subscription
 * (`error`: refused, no connection, or the connection was replaced while waiting).
 * Only `ready` means an empty read is "no rows".
 */
export type OnDemandResult = 'ready' | 'timeout' | 'error';

export interface OnDemandSubscriptionOptions {
  /** End the subscription after this long without an `ensure()`; `null` holds it until `release()` or a new connection. */
  idleMs?: number | null;
  /** Stop waiting for the first rows after this long; the caller then reads what the cache has. */
  applyTimeoutMs?: number;
  /** After an error, answer `error` at once for this long on the same connection, without a new subscribe. */
  retryMs?: number;
  warn?: (message: string) => void;
}

/** Default idle time: a conversation's follow-up question still finds the rows. */
export const ON_DEMAND_IDLE_MS = 5 * 60_000;
/** An errored subscription is retried at most this often: an admin may apply the new module meanwhile. */
export const ON_DEMAND_RETRY_MS = 5 * 60_000;
const APPLY_TIMEOUT_MS = 10_000;
/** The connection getter has no change event, so a waiter polls it this often. */
const CONNECTION_POLL_MS = 250;
/** setTimeout fires at once above this (and for Infinity). */
const MAX_TIMER_MS = 2 ** 31 - 1;

export class OnDemandSubscription {
  /** The connection of the current subscription. */
  private conn: unknown = null;
  private handle: { unsubscribe(): void } | null = null;
  private state: 'idle' | 'pending' | 'ready' = 'idle';
  /** Identifies the current subscribe, so a late callback of an earlier one is ignored. */
  private attempt: object | null = null;
  private settled: Promise<OnDemandResult> | null = null;
  private settle: ((result: OnDemandResult) => void) | null = null;
  /** The current subscribe already timed out once: the next waits default to 0. */
  private timedOut = false;
  private failedConn: unknown = null;
  private failedAt = 0;
  private idleTimer: ReturnType<typeof setTimeout> | null = null;
  private readonly idleMs: number | null;
  private readonly applyTimeoutMs: number;
  private readonly retryMs: number;
  private readonly warn: (message: string) => void;

  constructor(
    /** The current connection, read at each call (a reconnect replaces it). */
    private readonly getConnection: () => unknown,
    private readonly queries: string[],
    options?: OnDemandSubscriptionOptions,
  ) {
    this.idleMs = options?.idleMs === undefined ? ON_DEMAND_IDLE_MS : options.idleMs;
    this.applyTimeoutMs = options?.applyTimeoutMs ?? APPLY_TIMEOUT_MS;
    this.retryMs = options?.retryMs ?? ON_DEMAND_RETRY_MS;
    this.warn = options?.warn ?? ((m) => console.warn(m));
  }

  /** True while a subscription is held (applied or not). */
  get active(): boolean {
    return this.handle !== null;
  }

  /** True when the rows are in the cache of the current connection. */
  get ready(): boolean {
    return this.state === 'ready' && this.conn === this.getConnection();
  }

  /**
   * Make the rows readable from the cache and keep them for `idleMs` more.
   * Never rejects. `timeoutMs` overrides the apply wait; `0` starts the
   * subscription and answers at once (`timeout` while it is pending).
   */
  ensure(options?: { timeoutMs?: number }): Promise<OnDemandResult> {
    const conn = this.getConnection() as SubscribableConnection | null | undefined;
    if (!conn?.subscriptionBuilder) return Promise.resolve('error');
    if (this.queries.length === 0) return Promise.resolve('ready');
    if (conn !== this.conn) this.release(false);
    // A new connection forgets the error, and lets the old connection be collected.
    if (this.failedConn !== conn) this.failedConn = null;
    if (this.failedConn === conn && Date.now() - this.failedAt < this.retryMs) return Promise.resolve('error');
    if (this.state === 'idle') this.subscribe(conn);
    // After one timeout, later callers do not wait the full time again (as before ensure() reported states).
    const timeoutMs = Math.min(options?.timeoutMs ?? (this.timedOut ? 0 : this.applyTimeoutMs), MAX_TIMER_MS);
    this.touch(this.state === 'ready' ? 0 : timeoutMs);
    if (this.state === 'ready') return Promise.resolve('ready');
    if (!this.settled) return Promise.resolve('error');
    return this.wait(conn, this.settled, timeoutMs);
  }

  /** End the subscription now (also called by the idle timer). */
  release(clearIdle = true): void {
    if (clearIdle && this.idleTimer) {
      clearTimeout(this.idleTimer);
      this.idleTimer = null;
    }
    const handle = this.handle;
    this.forget();
    try {
      handle?.unsubscribe();
    } catch {
      // The connection is gone, and its subscriptions went with it.
    }
  }

  private subscribe(conn: SubscribableConnection): void {
    const attempt = {};
    this.attempt = attempt;
    this.conn = conn;
    this.state = 'pending';
    this.timedOut = false;
    this.settled = new Promise((resolve) => (this.settle = resolve));
    const fail = (message: string) => {
      if (this.attempt !== attempt) return;
      this.warn(message);
      this.failedConn = conn;
      this.failedAt = Date.now();
      this.forget();
    };
    try {
      const builder = conn.subscriptionBuilder();
      builder.onApplied(() => {
        if (this.attempt !== attempt) return;
        this.state = 'ready';
        this.settle?.('ready');
      });
      builder.onError((...args: unknown[]) => {
        const error = args.length > 1 ? args[1] : args[0];
        fail(`[turbotwin-sdk] on-demand subscription error: ${error instanceof Error ? error.message : String(error)}`);
      });
      const handle = builder.subscribe(this.queries);
      if (this.attempt === attempt) this.handle = handle;
      else handle?.unsubscribe?.(); // It failed inside subscribe().
    } catch (e) {
      fail(`[turbotwin-sdk] on-demand subscription failed: ${e instanceof Error ? e.message : String(e)}`);
    }
  }

  private wait(conn: unknown, settled: Promise<OnDemandResult>, timeoutMs: number): Promise<OnDemandResult> {
    if (timeoutMs <= 0) return Promise.resolve('timeout');
    return new Promise((resolve) => {
      let finished = false;
      const done = (result: OnDemandResult) => {
        if (finished) return;
        finished = true;
        clearTimeout(timer);
        clearInterval(poll);
        // The idle time counts from the end of the wait.
        if (result !== 'error') this.touch(0);
        resolve(result);
      };
      const timer = setTimeout(() => {
        if (this.settled === settled) this.timedOut = true;
        this.warn(`[turbotwin-sdk] on-demand subscription: no rows after ${timeoutMs} ms`);
        done('timeout');
      }, timeoutMs);
      // A replaced connection never answers: the waiter ends now, the next ensure() subscribes anew.
      const poll = setInterval(() => {
        if (this.getConnection() !== conn) done('error');
      }, CONNECTION_POLL_MS);
      (poll as { unref?: () => void }).unref?.();
      void settled.then(done);
    });
  }

  /** Drop the subscription state; a pending waiter gets `error`. */
  private forget(): void {
    const settle = this.settle;
    this.handle = null;
    this.conn = null;
    this.state = 'idle';
    this.attempt = null;
    this.settled = null;
    this.settle = null;
    settle?.('error');
  }

  /** Move the idle deadline; never before a waiter's `waitMs` ends, so it gets `ready` or `timeout`. */
  private touch(waitMs: number): void {
    if (this.idleMs === null) return;
    if (this.idleTimer) clearTimeout(this.idleTimer);
    this.idleTimer = setTimeout(
      () => {
        this.idleTimer = null;
        this.release(false);
      },
      Math.max(this.idleMs, waitMs),
    );
    // An idle timer must not keep the process alive.
    (this.idleTimer as { unref?: () => void }).unref?.();
  }
}

/** Tables to make readable, per module: `{ core: ['digital_twin'], multiplayer: [{ table, where }] }`. */
export type OnDemandTableNeeds = Partial<Record<string, SubscriptionTable[]>>;

/** One table's answer from {@link OnDemandTables.ensure}. */
export interface OnDemandTableResult {
  module: string;
  table: string;
  sql: string;
  result: OnDemandResult;
}

export interface OnDemandTables {
  /** Ensure every table in parallel; each answers for itself, so a refused view fails only itself. */
  ensure(needs: OnDemandTableNeeds, options?: { timeoutMs?: number }): Promise<OnDemandTableResult[]>;
  /** The subscriptions held now (applied or pending); `ready` when the rows are in the cache of the current connection. */
  active(): Array<{ module: string; table: string; sql: string; ready: boolean }>;
}

/**
 * One {@link OnDemandSubscription} per module and query, created on first use, so
 * concurrent tools that need the same table share one subscribe.
 */
export function onDemandTables(
  getConnection: (module: string) => unknown,
  options?: OnDemandSubscriptionOptions,
): OnDemandTables {
  const subs = new Map<string, OnDemandSubscription>();
  const tables = new Map<string, { module: string; table: string; sql: string }>();
  return {
    active() {
      return [...subs].filter(([, sub]) => sub.active).map(([key, sub]) => ({ ...tables.get(key)!, ready: sub.ready }));
    },
    ensure(needs, ensureOptions) {
      const pending: Promise<OnDemandTableResult>[] = [];
      for (const [module, entries] of Object.entries(needs)) {
        for (const entry of entries ?? []) {
          const sql = subscriptionQuery(entry);
          const key = `${module}\0${sql}`;
          let sub = subs.get(key);
          if (!sub) {
            sub = new OnDemandSubscription(() => getConnection(module), [sql], options);
            subs.set(key, sub);
          }
          const table = subscriptionTableName(entry);
          tables.set(key, { module, table, sql });
          pending.push(sub.ensure(ensureOptions).then((result) => ({ module, table, sql, result })));
        }
      }
      return Promise.all(pending);
    },
  };
}
