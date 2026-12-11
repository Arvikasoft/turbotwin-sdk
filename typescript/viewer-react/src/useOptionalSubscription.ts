/* eslint-disable @typescript-eslint/no-explicit-any -- SDK subscription builder is permissive by design */
import { useEffect, useState } from 'react';

/**
 * Best-effort, error-ISOLATED subscription for tables/views that may not exist
 * on the *deployed* module yet.
 *
 * A `SELECT` against a not-yet-deployed table fails its subscription — and if
 * that query rides in the SAME `subscribe([...])` call as the module's core
 * tables, the WHOLE set fails and the module is unusable for everyone. This
 * hook gives each optional query set its own `subscriptionBuilder`, so an apply
 * failure is swallowed here and can never fail the core set. When the lagging
 * module catches up, the data simply starts arriving on the next effect run.
 *
 * Deliberately no retry/backoff and no UI surfacing: a permanently-missing view
 * is a benign no-op — the panel reading it degrades to empty. Pass `null` for
 * either argument to pause.
 *
 * Returns `settled`: true once the set has applied, errored, or timed out for
 * the current connection, so a consumer can hold a loading state instead of
 * flashing "no records" — without ever hanging on a lagging module.
 *
 * The webclient has a near-copy of this hook in its connection-pool layer.
 * The two stay separate: sharing sixty lines is not worth making that layer
 * import this React/MUI package.
 */
const SETTLE_TIMEOUT_MS = 15_000;

interface SubscribableConnection {
  subscriptionBuilder: () => any;
}

export function useOptionalSubscription(
  connection: SubscribableConnection | null,
  queries: readonly string[] | null,
  label = 'optional',
): { settled: boolean } {
  // '\n' separator so distinct query lists never key-equal by accident.
  const queriesKey = queries?.join('\n') ?? '';
  const [settled, setSettled] = useState(false);

  useEffect(() => {
    if (!queries || queries.length === 0) {
      setSettled(true); // nothing to wait for
      return;
    }
    if (!connection) {
      setSettled(false); // paused — waiting on a connection
      return;
    }
    setSettled(false);

    let cancelled = false;
    let handle: { isActive: () => boolean; unsubscribe: () => void } | null = null;
    const settle = () => {
      if (!cancelled) setSettled(true);
    };
    const timer = setTimeout(settle, SETTLE_TIMEOUT_MS);

    try {
      handle = connection
        .subscriptionBuilder()
        .onApplied(() => settle())
        .onError((ctx: any) => {
          settle();
          const raw = ctx?.event;
          const message =
            raw instanceof Error
              ? raw.message
              : typeof raw === 'string'
                ? raw
                : 'subscription error';
          // Swallowed by design — isolated from the core subscription set. A
          // missing table/view just means the deployed module lags the client.
          console.warn(`[viewer] optional subscription "${label}" skipped: ${message}`);
        })
        .subscribe([...queries]);
    } catch (err) {
      settle();
      console.warn(
        `[viewer] optional subscription "${label}" threw: ${err instanceof Error ? err.message : String(err)}`,
      );
    }

    return () => {
      cancelled = true;
      clearTimeout(timer);
      try {
        if (handle && handle.isActive()) handle.unsubscribe();
      } catch {
        /* already ended / unsubscribed */
      }
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [connection, queriesKey, label]);

  return { settled };
}
