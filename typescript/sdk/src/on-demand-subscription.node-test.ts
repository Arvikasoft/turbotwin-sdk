import { afterEach, beforeEach, describe, expect, it, vi } from 'vite-plus/test';
import { ON_DEMAND_RETRY_MS, OnDemandSubscription, onDemandTables } from './on-demand-subscription.js';

/** A connection that records each subscribe and lets the test answer it. */
function fakeConnection() {
  const subs: Array<{ queries: string[]; applied: () => void; error: (e: Error) => void; unsubscribed: boolean }> = [];
  const conn = {
    subs,
    subscriptionBuilder() {
      let onApplied = () => {};
      let onError: (...args: unknown[]) => void = () => {};
      return {
        onApplied(cb: () => void) {
          onApplied = cb;
        },
        onError(cb: (...args: unknown[]) => void) {
          onError = cb;
        },
        subscribe(queries: string[]) {
          const sub = { queries, applied: () => onApplied(), error: (e: Error) => onError({}, e), unsubscribed: false };
          subs.push(sub);
          return {
            unsubscribe() {
              sub.unsubscribed = true;
            },
          };
        },
      };
    },
  };
  return conn;
}

const QUERIES = ['SELECT * FROM primitive_telemetry_double', 'SELECT * FROM twin_transform'];

describe('OnDemandSubscription', () => {
  beforeEach(() => vi.useFakeTimers());
  afterEach(() => vi.useRealTimers());

  it('subscribes on the first ensure and resolves when the rows are applied', async () => {
    const conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES);
    expect(sub.active).toBe(false);

    let ready = false;
    const p = sub.ensure().then((r) => ((ready = true), r));
    expect(conn.subs).toHaveLength(1);
    expect(conn.subs[0].queries).toEqual(QUERIES);
    await Promise.resolve();
    expect(ready).toBe(false);

    conn.subs[0].applied();
    expect(await p).toBe('ready');
    expect(ready).toBe(true);
    expect(sub.active).toBe(true);
  });

  it('holds one subscription across calls, and ends it after the idle time', async () => {
    const conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { idleMs: 1000 });
    const first = sub.ensure();
    conn.subs[0].applied();
    await first;

    vi.advanceTimersByTime(900);
    await sub.ensure();
    expect(conn.subs).toHaveLength(1);

    // The second call moved the deadline: 900 ms later the rows are still held.
    vi.advanceTimersByTime(900);
    expect(conn.subs[0].unsubscribed).toBe(false);
    vi.advanceTimersByTime(200);
    expect(conn.subs[0].unsubscribed).toBe(true);
    expect(sub.active).toBe(false);

    // The next reader subscribes again.
    const again = sub.ensure();
    expect(conn.subs).toHaveLength(2);
    conn.subs[1].applied();
    await again;
  });

  it('subscribes again on the connection a reconnect made', async () => {
    let conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES);
    const first = sub.ensure();
    conn.subs[0].applied();
    await first;

    const old = conn;
    conn = fakeConnection();
    const second = sub.ensure();
    expect(conn.subs).toHaveLength(1);
    conn.subs[0].applied();
    await second;
    // The old connection is gone; its handle is released without an error.
    expect(old.subs[0].unsubscribed).toBe(true);
  });

  it('answers error at once inside the retry window, and subscribes again after it', async () => {
    const conn = fakeConnection();
    const warn = vi.fn();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn, retryMs: 1000 });
    const first = sub.ensure();
    conn.subs[0].error(new Error('no such table: twin_transform'));
    expect(await first).toBe('error');
    expect(warn).toHaveBeenCalledWith(expect.stringContaining('no such table: twin_transform'));
    expect(sub.active).toBe(false);

    // Inside the window: no new subscribe.
    expect(await sub.ensure()).toBe('error');
    expect(conn.subs).toHaveLength(1);

    vi.advanceTimersByTime(1000);
    const second = sub.ensure();
    expect(conn.subs).toHaveLength(2);
    conn.subs[1].applied();
    expect(await second).toBe('ready');
    expect(sub.active).toBe(true);
  });

  it('defaults the retry window to five minutes', async () => {
    const conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn: () => {} });
    const first = sub.ensure();
    conn.subs[0].error(new Error('refused'));
    await first;
    vi.advanceTimersByTime(ON_DEMAND_RETRY_MS - 1);
    expect(await sub.ensure()).toBe('error');
    expect(conn.subs).toHaveLength(1);
    vi.advanceTimersByTime(1);
    void sub.ensure();
    expect(conn.subs).toHaveLength(2);
  });

  it('forgets an error on a new connection', async () => {
    let conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn: () => {} });
    const first = sub.ensure();
    conn.subs[0].error(new Error('refused'));
    await first;
    conn = fakeConnection();
    const second = sub.ensure();
    expect(conn.subs).toHaveLength(1);
    conn.subs[0].applied();
    expect(await second).toBe('ready');
  });

  it('resolves a waiter at once when its connection is replaced, and the next ensure subscribes on the new one', async () => {
    let conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn: () => {}, applyTimeoutMs: 10_000 });
    let result: string | undefined;
    const waiting = sub.ensure().then((r) => (result = r));
    const old = conn;
    conn = fakeConnection();
    await vi.advanceTimersByTimeAsync(500);
    await waiting;
    expect(result).toBe('error');

    const next = sub.ensure();
    expect(conn.subs).toHaveLength(1);
    expect(old.subs[0].unsubscribed).toBe(true);
    conn.subs[0].applied();
    expect(await next).toBe('ready');
  });

  it('shares one subscribe between concurrent calls', async () => {
    const conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES);
    const a = sub.ensure();
    const b = sub.ensure();
    expect(conn.subs).toHaveLength(1);
    conn.subs[0].applied();
    expect(await Promise.all([a, b])).toEqual(['ready', 'ready']);
  });

  it('reports ready synchronously, and only on the current connection', async () => {
    let conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES);
    void sub.ensure();
    expect(sub.ready).toBe(false);
    conn.subs[0].applied();
    expect(sub.ready).toBe(true);
    conn = fakeConnection();
    expect(sub.ready).toBe(false);
  });

  it('is ready at once when the connection applies inside subscribe', async () => {
    const conn = fakeConnection();
    const sync = {
      subscriptionBuilder() {
        const b = conn.subscriptionBuilder();
        return {
          ...b,
          onApplied(cb: () => void) {
            b.onApplied(cb);
          },
          subscribe(queries: string[]) {
            const h = b.subscribe(queries);
            conn.subs.at(-1)!.applied();
            return h;
          },
        };
      },
    };
    const sub = new OnDemandSubscription(() => sync, QUERIES);
    const p = sub.ensure();
    expect(sub.ready).toBe(true);
    expect(await p).toBe('ready');
  });

  it('holds the rows without an idle release when idleMs is null', async () => {
    const conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { idleMs: null });
    const p = sub.ensure();
    conn.subs[0].applied();
    await p;
    vi.advanceTimersByTime(24 * 60 * 60_000);
    expect(conn.subs[0].unsubscribed).toBe(false);
    expect(vi.getTimerCount()).toBe(0);
  });

  it('starts the subscription without waiting when timeoutMs is 0', async () => {
    const conn = fakeConnection();
    const warn = vi.fn();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn });
    expect(await sub.ensure({ timeoutMs: 0 })).toBe('timeout');
    expect(conn.subs).toHaveLength(1);
    expect(warn).not.toHaveBeenCalled();
    conn.subs[0].applied();
    expect(await sub.ensure({ timeoutMs: 0 })).toBe('ready');
  });

  it('stops waiting when the rows do not arrive, so a tool call never hangs', async () => {
    const conn = fakeConnection();
    const warn = vi.fn();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn, applyTimeoutMs: 50 });
    const p = sub.ensure();
    vi.advanceTimersByTime(50);
    expect(await p).toBe('timeout');
    expect(warn).toHaveBeenCalledWith(expect.stringContaining('no rows after 50 ms'));

    // The subscription is still pending: rows that arrive later make the next call ready.
    conn.subs[0].applied();
    expect(await sub.ensure()).toBe('ready');
    expect(conn.subs).toHaveLength(1);
  });

  it('after one timeout, the next call answers timeout without waiting again', async () => {
    const conn = fakeConnection();
    const warn = vi.fn();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn, applyTimeoutMs: 50 });
    const first = sub.ensure();
    vi.advanceTimersByTime(50);
    expect(await first).toBe('timeout');

    // A tool step after the first must not block for the full wait again.
    expect(await sub.ensure()).toBe('timeout');
    expect(warn).toHaveBeenCalledTimes(1);
    expect(conn.subs).toHaveLength(1);
    // An explicit wait still waits.
    const explicit = sub.ensure({ timeoutMs: 20 });
    conn.subs[0].applied();
    expect(await explicit).toBe('ready');
  });

  it('ignores a late callback of a replaced subscribe', async () => {
    let conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn: () => {} });
    void sub.ensure({ timeoutMs: 0 });
    const old = conn;
    conn = fakeConnection();
    void sub.ensure({ timeoutMs: 0 });
    expect(conn.subs).toHaveLength(1);

    old.subs[0].applied();
    old.subs[0].error(new Error('late'));
    expect(sub.ready).toBe(false);
    expect(sub.active).toBe(true);
    conn.subs[0].applied();
    expect(await sub.ensure()).toBe('ready');
  });

  it('unsubscribes a handle whose subscribe failed inside subscribe()', async () => {
    const conn = fakeConnection();
    const failing = {
      subscriptionBuilder() {
        const b = conn.subscriptionBuilder();
        return {
          ...b,
          subscribe(queries: string[]) {
            const h = b.subscribe(queries);
            conn.subs.at(-1)!.error(new Error('refused'));
            return h;
          },
        };
      },
    };
    const sub = new OnDemandSubscription(() => failing, QUERIES, { warn: () => {} });
    expect(await sub.ensure()).toBe('error');
    expect(sub.active).toBe(false);
    expect(conn.subs[0].unsubscribed).toBe(true);
  });

  it('does not release on idle while a waiter still waits', async () => {
    const conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { idleMs: 100, applyTimeoutMs: 1000, warn: () => {} });
    let result: string | undefined;
    const p = sub.ensure().then((r) => (result = r));
    await vi.advanceTimersByTimeAsync(500);
    expect(result).toBeUndefined();
    conn.subs[0].applied();
    await p;
    expect(result).toBe('ready');
  });

  it('waits for a non-finite timeoutMs instead of timing out at once', async () => {
    const conn = fakeConnection();
    const sub = new OnDemandSubscription(() => conn, QUERIES, { warn: () => {} });
    let result: string | undefined;
    const p = sub.ensure({ timeoutMs: Infinity }).then((r) => (result = r));
    await vi.advanceTimersByTimeAsync(100);
    expect(result).toBeUndefined();
    conn.subs[0].applied();
    await p;
    expect(result).toBe('ready');
  });

  it('does nothing without a connection (an org-scoped agent has no telemetry of its own)', async () => {
    const sub = new OnDemandSubscription(() => undefined, QUERIES);
    expect(await sub.ensure()).toBe('error');
    expect(sub.active).toBe(false);
  });
});

describe('onDemandTables', () => {
  beforeEach(() => vi.useFakeTimers());
  afterEach(() => vi.useRealTimers());

  it('makes one subscribe per table for two concurrent ensure calls', async () => {
    const core = fakeConnection();
    const tables = onDemandTables(() => core);
    const a = tables.ensure({ core: ['digital_twin'] });
    const b = tables.ensure({ core: ['digital_twin'] });
    expect(core.subs.map((s) => s.queries)).toEqual([['SELECT * FROM digital_twin']]);
    core.subs[0].applied();
    const [ra, rb] = await Promise.all([a, b]);
    expect(ra).toEqual([{ module: 'core', table: 'digital_twin', sql: 'SELECT * FROM digital_twin', result: 'ready' }]);
    expect(rb).toEqual(ra);
  });

  it('a failing table does not block its sibling', async () => {
    const core = fakeConnection();
    const tables = onDemandTables(() => core, { warn: () => {} });
    const p = tables.ensure({ core: ['digital_twin', 'my_missing_view'] });
    expect(core.subs).toHaveLength(2);
    core.subs[0].applied();
    core.subs[1].error(new Error('no such table: my_missing_view'));
    expect((await p).map((r) => [r.table, r.result])).toEqual([
      ['digital_twin', 'ready'],
      ['my_missing_view', 'error'],
    ]);
  });

  it('keys by module and SQL: a WHERE entry is its own subscription', async () => {
    const conns: Record<string, ReturnType<typeof fakeConnection>> = {
      multiplayer: fakeConnection(),
      core: fakeConnection(),
    };
    const tables = onDemandTables((module) => conns[module]);
    const p = tables.ensure({
      multiplayer: [{ table: 'presence_state', where: 'user_identity = :sender' }, 'presence_state'],
      core: ['presence_state'],
    });
    expect(conns.multiplayer.subs.map((s) => s.queries)).toEqual([
      ['SELECT * FROM presence_state WHERE user_identity = :sender'],
      ['SELECT * FROM presence_state'],
    ]);
    expect(conns.core.subs).toHaveLength(1);
    for (const c of Object.values(conns)) for (const s of c.subs) s.applied();
    expect((await p).every((r) => r.result === 'ready')).toBe(true);
  });

  it('releases an idle table and re-subscribes it on a new connection', async () => {
    let core = fakeConnection();
    const tables = onDemandTables(() => core, { idleMs: 1000 });
    const first = tables.ensure({ core: ['digital_twin'] });
    core.subs[0].applied();
    await first;
    vi.advanceTimersByTime(1000);
    expect(core.subs[0].unsubscribed).toBe(true);

    core = fakeConnection();
    const again = tables.ensure({ core: ['digital_twin'] });
    expect(core.subs).toHaveLength(1);
    core.subs[0].applied();
    expect((await again)[0].result).toBe('ready');
  });

  it('reports a timeout per table', async () => {
    const core = fakeConnection();
    const tables = onDemandTables(() => core, { applyTimeoutMs: 50, warn: () => {} });
    const p = tables.ensure({ core: ['digital_twin'] });
    vi.advanceTimersByTime(50);
    expect((await p)[0].result).toBe('timeout');
  });

  it('active() lists the held subscriptions, pending or ready, and drops a released one', async () => {
    const core = fakeConnection();
    const tables = onDemandTables(() => core, { idleMs: 1000 });
    expect(tables.active()).toEqual([]);
    const p = tables.ensure({ core: ['my_view', { table: 'digital_twin', where: "twin_id = 't1'" }] });
    expect(tables.active().map((s) => [s.table, s.ready])).toEqual([
      ['my_view', false],
      ['digital_twin', false],
    ]);
    core.subs[0].applied();
    core.subs[1].applied();
    await p;
    expect(tables.active()).toEqual([
      { module: 'core', table: 'my_view', sql: 'SELECT * FROM my_view', ready: true },
      { module: 'core', table: 'digital_twin', sql: "SELECT * FROM digital_twin WHERE twin_id = 't1'", ready: true },
    ]);
    vi.advanceTimersByTime(1000);
    expect(tables.active()).toEqual([]);
  });
});
