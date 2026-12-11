import { afterEach, beforeEach, describe, expect, it, vi } from 'vite-plus/test';
import { ON_DEMAND_IDLE_MS, ON_DEMAND_RETRY_MS } from './on-demand-subscription.js';
import { ensureMemorySubscription, memorySubscriptionReady, type MemoryFilesConnectionLike } from './tool-handlers/memory.js';

/** A memory connection that records each subscribe and lets the test answer it. */
function fakeMemoryConnection() {
  const subs: Array<{ applied: () => void; error: (e: Error) => void; unsubscribed: boolean }> = [];
  const conn = {
    subs,
    db: { my_memory_files: { iter: () => [] } },
    reducers: { writeMemoryFile() {}, deleteMemoryFile() {} },
    subscriptionBuilder() {
      let onApplied = () => {};
      let onError: (...args: unknown[]) => void = () => {};
      const builder = {
        onApplied(cb: () => void) {
          onApplied = cb;
          return builder;
        },
        onError(cb: (...args: unknown[]) => void) {
          onError = cb;
          return builder;
        },
        subscribe() {
          const sub = { applied: () => onApplied(), error: (e: Error) => onError({}, e), unsubscribed: false };
          subs.push(sub);
          return {
            unsubscribe() {
              sub.unsubscribed = true;
            },
          };
        },
      };
      return builder;
    },
  };
  return conn as typeof conn & MemoryFilesConnectionLike;
}

describe('memory subscription', () => {
  beforeEach(() => {
    vi.useFakeTimers();
    vi.spyOn(console, 'warn').mockImplementation(() => {});
  });
  afterEach(() => {
    vi.useRealTimers();
    vi.restoreAllMocks();
  });

  it('is false while pending, true once applied, and held with no idle release', () => {
    const conn = fakeMemoryConnection();
    expect(ensureMemorySubscription(conn)).toBe(false);
    expect(conn.subs).toHaveLength(1);
    conn.subs[0].applied();
    expect(ensureMemorySubscription(conn)).toBe(true);

    vi.advanceTimersByTime(ON_DEMAND_IDLE_MS * 2);
    expect(conn.subs[0].unsubscribed).toBe(false);
    expect(ensureMemorySubscription(conn)).toBe(true);
    expect(conn.subs).toHaveLength(1);
  });

  it('after an error, subscribes again only after the retry window', async () => {
    const conn = fakeMemoryConnection();
    ensureMemorySubscription(conn);
    conn.subs[0].error(new Error('no such table'));
    expect(await memorySubscriptionReady(conn)).toBe(false);
    expect(conn.subs).toHaveLength(1);

    vi.advanceTimersByTime(ON_DEMAND_RETRY_MS);
    expect(ensureMemorySubscription(conn)).toBe(false);
    expect(conn.subs).toHaveLength(2);
  });

  it('memorySubscriptionReady waits for the first attach', async () => {
    const conn = fakeMemoryConnection();
    const ready = memorySubscriptionReady(conn, 1000);
    conn.subs[0].applied();
    expect(await ready).toBe(true);
    expect(await memorySubscriptionReady(null)).toBe(false);
  });
});
