/**
 * watchDriverConfig — the config half of the driver contract.
 *
 * A **driver** is an external container that does work a module can't: a
 * simulator generating telemetry, a scenario materializer, an ML scorer, an FMU
 * runner. A Spacetime module cannot hold a WebSocket client connection (HTTP
 * procedures only), so the compute lives in a container while its **config stays
 * server-side** — editable from the product UI with no redeploy, pushed to the
 * driver by subscription, and time-travellable like any other table.
 *
 * That leaves every driver writing the same loop, and it is not the loop it
 * looks like:
 *
 * - A structural config change fires a **burst** of row events (delete + insert
 *   per unit, ×N units). Rebuilding per event rebuilds N times and can restart
 *   the simulation mid-write. Debounce.
 * - "Something changed" is not "rebuild". A driver cares about the **epoch** —
 *   a counter the module bumps on structural change — not about every row touch.
 *   Live-editing one tuning knob should not tear down the world.
 * - Rebuilds are usually async and usually slow. A second epoch bump arriving
 *   mid-rebuild must not start a concurrent one, and must not be dropped either.
 * - `onInsert`/`onUpdate`/`onDelete` return **void, not unsubscribers** — you
 *   must keep named handlers and call `removeOn*`. Getting this wrong leaks a
 *   handler per reconnect, which is invisible until the driver has been up for
 *   a week.
 *
 * This does NOT subscribe. `ConnectionManager` already owns subscription and
 * derives one `SELECT` per table from the bindings — it can never emit
 * `SELECT * FROM *` (the schema-drift crash-loop) and correctly skips
 * `subscriptionBuilder()` entirely for an empty table list, because Spacetime's
 * `subscribe([])` throws. Point this at tables that are already subscribed.
 *
 *   const stop = watchDriverConfig({
 *     tables: [db.simControl],          // the EPOCH-BEARING table, usually just this
 *     epoch: () => db.simControl.id.find(0)?.configEpoch,
 *     onRebuild: async (epoch) => { await sim.rebuildFrom(readConfig(db), epoch); },
 *     debounceMs: 0,                    // no burst to coalesce — see below
 *     logger,
 *   });
 *
 * **Watch the epoch-bearing table only, if your module bumps the epoch in the
 * same transaction as the config rows.** Then a burst of twenty `set_sim_unit`
 * calls fires nothing at all — the epoch bump is the coalescing signal, the
 * debounce has no burst left to swallow, and `debounceMs: 0` removes the latency
 * it would otherwise add to a single edit. This is the better shape, and the
 * one production simulator modules have converged on.
 *
 * Pass the other config tables (and keep the debounce) only when row changes can
 * land WITHOUT an epoch bump and you still need to notice them — then the
 * debounce is doing real work. Note that a purely in-place change (a tuning knob
 * that shouldn't rebuild the world) is better handled by its own `onUpdate`
 * handler than by widening this watcher.
 */

import type { SdkLogger } from '../connection.js';

/**
 * The slice of a generated table handle this needs. Structural on purpose, so it
 * works with any module's bindings without importing them. `onUpdate` is
 * optional: Spacetime only emits updates for tables with a primary key.
 */
export interface ConfigTableLike {
  onInsert(cb: (...args: never[]) => void): void;
  removeOnInsert(cb: (...args: never[]) => void): void;
  onDelete(cb: (...args: never[]) => void): void;
  removeOnDelete(cb: (...args: never[]) => void): void;
  onUpdate?(cb: (...args: never[]) => void): void;
  removeOnUpdate?(cb: (...args: never[]) => void): void;
}

export interface WatchDriverConfigOptions {
  /** Already-subscribed config tables to watch for row events. */
  tables: ConfigTableLike[];
  /**
   * Current config epoch. `undefined` means "not readable yet" — the config row
   * hasn't arrived, or the project has never been configured. Undefined never
   * triggers a rebuild; the first defined value does.
   */
  epoch: () => number | undefined;
  /**
   * Rebuild the driver's world from current config. Awaited — an un-awaited
   * rejection here becomes an unhandledRejection, and in a container whose crash
   * handler logs to the same ring buffer it ships, that is a self-amplifying log
   * loop of hundreds of lines a second.
   */
  onRebuild: (epoch: number) => void | Promise<void>;
  /**
   * Coalescing window for a burst of row events. Default 250ms — long enough to
   * swallow a multi-row structural edit, short enough to feel immediate.
   */
  debounceMs?: number;
  /**
   * Call `onRebuild` once at start if the epoch is already readable. Default
   * true: a driver that connects to an already-configured project must build its
   * world without waiting for someone to touch the config.
   */
  fireImmediately?: boolean;
  logger?: SdkLogger;
}

const DEFAULT_DEBOUNCE_MS = 250;

const noopLogger: SdkLogger = { info: () => {}, warn: () => {}, error: () => {} };

/**
 * Watch config tables and rebuild on epoch change. Returns a `stop()` that
 * removes every handler and cancels a pending debounce; safe to call twice.
 */
export function watchDriverConfig(opts: WatchDriverConfigOptions): () => void {
  const logger = opts.logger ?? noopLogger;
  const debounceMs = opts.debounceMs ?? DEFAULT_DEBOUNCE_MS;

  let lastEpoch: number | undefined;
  let timer: NodeJS.Timeout | null = null;
  let rebuilding = false;
  /** An epoch bump seen while a rebuild was in flight — run once, after. */
  let missed = false;
  let stopped = false;

  const runRebuild = async (): Promise<void> => {
    if (stopped) return;
    const epoch = opts.epoch();
    if (epoch === undefined) return; // config not readable yet
    if (epoch === lastEpoch) return; // row churn, not a structural change

    if (rebuilding) {
      // Don't start a concurrent rebuild, and don't drop this bump either —
      // `lastEpoch` is deliberately NOT advanced, so the replay below re-reads
      // the newest epoch once the in-flight rebuild finishes.
      missed = true;
      return;
    }

    rebuilding = true;
    lastEpoch = epoch;
    try {
      await opts.onRebuild(epoch);
    } catch (err) {
      // A driver that dies on one bad config can't be fixed by editing the
      // config — which is the whole point of server-side config. Log and stay up.
      logger.error('[driverConfig] rebuild failed', err);
    } finally {
      rebuilding = false;
    }

    if (missed && !stopped) {
      missed = false;
      await runRebuild();
    }
  };

  const onRowEvent = (): void => {
    if (stopped) return;
    if (timer) clearTimeout(timer);
    timer = setTimeout(() => {
      timer = null;
      void runRebuild();
    }, debounceMs);
  };

  // Spacetime's onInsert/onUpdate/onDelete return void, not unsubscribers — hold the
  // named handler and hand the SAME reference back to removeOn*.
  for (const table of opts.tables) {
    table.onInsert(onRowEvent);
    table.onDelete(onRowEvent);
    table.onUpdate?.(onRowEvent);
  }

  if (opts.fireImmediately !== false) void runRebuild();

  return () => {
    if (stopped) return;
    stopped = true;
    if (timer) {
      clearTimeout(timer);
      timer = null;
    }
    for (const table of opts.tables) {
      table.removeOnInsert(onRowEvent);
      table.removeOnDelete(onRowEvent);
      table.removeOnUpdate?.(onRowEvent);
    }
  };
}
