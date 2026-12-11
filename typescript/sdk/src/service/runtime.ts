/**
 * ServiceRuntime — the liveness half of the platform's container contract:
 * heartbeat + log shipping, with the hardening both of them need.
 *
 * Every deployed container needs this, agent or not. It is deliberately
 * dependency-free (no LangChain, no OpenAI) so a simulator or connector can use
 * it without pulling an AI stack.
 *
 * The two loops look trivial and are not. See `sendLogDelta` below: an
 * un-awaited reducer call turns a rejected heartbeat into a self-amplifying log
 * loop of hundreds of lines a second.
 */

import type { SdkLogger } from '../connection.js';
import { initLogCapture, stopLogCapture, getLogDelta } from './log-capture.js';

/** The two org-module reducers a service reports through. */
export interface ServiceReducersLike {
  serviceHeartbeat(args: { serviceId: number; healthJson: string }): unknown;
  reportServiceLogs(args: { serviceId: number; linesJson: string }): unknown;
}

export interface ServiceRuntimeOptions {
  /**
   * Provisioned service id. Without it there is nothing to report *as*, so both
   * loops stay off (the service still runs — it just reports nothing).
   */
  serviceId?: number;
  /**
   * Org-module reducers, e.g. `() => connections.org?.reducers`. Resolved lazily
   * because the org connection usually doesn't exist yet at construction time.
   */
  getReducers: () => Partial<ServiceReducersLike> | undefined;
  /**
   * Replace the org connection, e.g.
   * `() => manager.isModuleConnected('org') && manager.manualReconnect('org')`. Called
   * when MAX_MISSED_HEARTBEATS beats in a row got no reply: a half-open socket gives
   * no close event until TCP times out (minutes), and a reducer call on
   * it settles only when the server replies, so heartbeats wait forever. The
   * isModuleConnected check leaves a failed attempt to the manager's backoff:
   * manualReconnect resets it to 1 s.
   */
  reconnect?: () => unknown;
  /** Health payload sent with each heartbeat. Anything JSON-serializable. */
  getHealth: () => unknown;
  logger?: SdkLogger;
  /** Default 60s. */
  heartbeatIntervalMs?: number;
  /** Default 1s (deltas are small; the server keeps only the last 100 lines). */
  logIntervalMs?: number;
  /** Ring-buffer size for captured stdout/stderr. Default 100. */
  maxLogLines?: number;
  /**
   * Default true: this service is the process, so the runtime may patch
   * stdout/stderr, ship that process-wide buffer and install crash handlers.
   * False (one of several services in one process, e.g. a Turbot per org in
   * a shared host): log capture, log shipping and crash handlers are off, and
   * only the per-service heartbeat runs. The captured buffer is process-wide,
   * so shipping it would send other orgs' lines to this one. Such a service
   * ships no log lines, so its log view stays empty.
   */
  ownsProcess?: boolean;
}

const DEFAULT_HEARTBEAT_MS = 60_000;
const DEFAULT_LOG_INTERVAL_MS = 1_000;
/** Disable log reporting after this many consecutive failures (back-off). */
const MAX_LOG_REPORT_FAILURES = 3;
/** A heartbeat with no reply after this long is a miss. */
const HEARTBEAT_TIMEOUT_MS = 20_000;
/** Misses in a row before the org connection is replaced (see `reconnect`). */
const MAX_MISSED_HEARTBEATS = 2;

const noopLogger: SdkLogger = { info: () => {}, warn: () => {}, error: () => {} };

export class ServiceRuntime {
  private opts: ServiceRuntimeOptions;
  private logger: SdkLogger;
  private heartbeatTimer: NodeJS.Timeout | null = null;
  private logTimer: NodeJS.Timeout | null = null;
  private logReportFailures = 0;
  private missedHeartbeats = 0;
  private logReportingDisabled = false;
  private crashHandlersInstalled = false;
  private readonly ownsProcess: boolean;

  constructor(opts: ServiceRuntimeOptions) {
    this.opts = opts;
    this.logger = opts.logger ?? noopLogger;
    this.ownsProcess = opts.ownsProcess ?? true;
  }

  /**
   * Begin intercepting stdout/stderr into the ring buffer. Call this FIRST —
   * before connecting, before any slow init — or startup failures (the ones you
   * most need) never make it into the buffer. Idempotent.
   */
  captureLogs(): void {
    if (!this.ownsProcess) return;
    initLogCapture(this.opts.maxLogLines);
  }

  /**
   * Start reporting. Call once the org connection exists — reducer calls are how
   * both loops report, so neither can do anything before then.
   */
  start(): void {
    this.startLogReporting();
    this.startHeartbeat();
    this.installCrashHandlers();
  }

  startLogReporting(): void {
    const serviceId = this.opts.serviceId;
    if (!this.ownsProcess || serviceId === undefined || this.logTimer) return;

    this.logTimer = setInterval(() => {
      // Fire-and-forget is safe ONLY because sendLogDelta is self-catching: a
      // rejection escaping here would surface as an unhandledRejection, feed the
      // crash handler, and re-enter the buffer it was trying to ship.
      void this.sendLogDelta(serviceId);
    }, this.opts.logIntervalMs ?? DEFAULT_LOG_INTERVAL_MS);

    this.logger.info(`Log reporting started (serviceId=${serviceId}, delta mode)`);
  }

  startHeartbeat(): void {
    const serviceId = this.opts.serviceId;
    if (serviceId === undefined || this.heartbeatTimer) return;

    void this.sendHeartbeat(serviceId); // immediate first beat
    this.heartbeatTimer = setInterval(() => {
      void this.sendHeartbeat(serviceId);
    }, this.opts.heartbeatIntervalMs ?? DEFAULT_HEARTBEAT_MS);

    this.logger.info(`Heartbeat started (serviceId=${serviceId})`);
  }

  /**
   * Ship crash context before the process dies. Without this, the most important
   * log lines a service ever produces are the ones it never sends.
   */
  installCrashHandlers(): void {
    if (!this.ownsProcess || this.crashHandlersInstalled) return;
    this.crashHandlersInstalled = true;

    const crashFlush = (error: unknown) => {
      const msg = error instanceof Error ? error.stack || error.message : String(error);
      this.logger.error(`Unhandled error: ${msg}`);
      // Only flush while reporting is healthy. If it's been disabled (e.g. an
      // identity rejection), a crash during a doomed-report storm would just keep
      // manufacturing lines to ship.
      if (this.opts.serviceId !== undefined && !this.logReportingDisabled) {
        void this.sendLogDelta(this.opts.serviceId);
      }
    };

    process.on('uncaughtException', (err) => {
      crashFlush(err);
      process.exit(1);
    });
    process.on('unhandledRejection', (reason) => {
      crashFlush(reason);
    });
  }

  /** Stop both loops, flush a final delta, and restore stdout/stderr. */
  async stop(): Promise<void> {
    if (this.heartbeatTimer) {
      clearInterval(this.heartbeatTimer);
      this.heartbeatTimer = null;
    }
    this.stopLogReporting();

    // Final flush AFTER clearing the interval — captures shutdown messages.
    if (this.opts.serviceId !== undefined && !this.logReportingDisabled) {
      await this.sendLogDelta(this.opts.serviceId);
    }
  }

  private stopLogReporting(): void {
    if (this.logTimer) {
      clearInterval(this.logTimer);
      this.logTimer = null;
    }
    // Not ours to stop when we never started it: another service may be capturing.
    if (this.ownsProcess) stopLogCapture();
  }

  private async sendLogDelta(serviceId: number): Promise<void> {
    // The one gate for every flush (interval, stop, crash): the buffer is process-wide.
    if (!this.ownsProcess || this.logReportingDisabled) return;
    const reducers = this.opts.getReducers();
    if (typeof reducers?.reportServiceLogs !== 'function') return;

    // getLogDelta() drains `pending`. We deliberately do NOT requeue on failure:
    // dropping a delta is far cheaper than risking a resend loop, and the org
    // module only keeps the last 100 lines anyway.
    const linesJson = getLogDelta();
    if (!linesJson) return; // nothing new

    try {
      // MUST await. A SpacetimeDB reducer call returns a Promise that rejects on
      // server-side errors (e.g. the org module's "must come from the service's
      // own identity" guard). A bare un-awaited call leaks that rejection as an
      // unhandledRejection, which the crash handler logs AND re-sends —
      // manufacturing a new error line every cycle: a feedback loop of hundreds
      // of log lines a second.
      await reducers.reportServiceLogs({ serviceId, linesJson });
      this.logReportFailures = 0; // recovered from any transient failures
    } catch (error) {
      this.handleLogReportFailure(error);
    }
  }

  /**
   * Back off / disable log reporting when the org module rejects our deltas. A
   * permanent rejection (identity/authorization) disables immediately; transient
   * ones disable after MAX_LOG_REPORT_FAILURES. Once disabled we also stop
   * capture, so the `pending` buffer nothing drains anymore cannot grow unbounded.
   */
  private handleLogReportFailure(error: unknown): void {
    if (this.logReportingDisabled) return;

    const msg = error instanceof Error ? error.message : String(error);
    const permanent = /identity|unauthor|not authorized|permission|forbidden/i.test(msg);
    this.logReportFailures++;

    if (permanent || this.logReportFailures >= MAX_LOG_REPORT_FAILURES) {
      this.logReportingDisabled = true;
      this.stopLogReporting(); // clears the interval AND stops capture (drains the leak)
      // This warning will not be shipped (reporting is now disabled), so it cannot
      // re-enter the report buffer and re-trigger a failure.
      this.logger.warn(
        `Log reporting disabled after ${this.logReportFailures} failure(s): ${msg}. ` +
          `This service's identity is likely not authorized to report logs — set a ` +
          `provisioned serviceId, or omit serviceId to run without reporting.`,
      );
    }
  }

  private async sendHeartbeat(serviceId: number): Promise<void> {
    const reducers = this.opts.getReducers();
    if (typeof reducers?.serviceHeartbeat !== 'function') return;
    const timedOut = Symbol('timeout');
    let timer: NodeJS.Timeout | undefined;
    try {
      // MUST await — same un-awaited-rejection hazard as sendLogDelta. The race
      // keeps a handler on the call, so its late rejection stays handled too.
      const result = await Promise.race([
        reducers.serviceHeartbeat({ serviceId, healthJson: JSON.stringify(this.opts.getHealth()) }),
        new Promise((resolve) => (timer = setTimeout(resolve, HEARTBEAT_TIMEOUT_MS, timedOut))),
      ]);
      if (result === timedOut) return this.missedHeartbeat();
    } catch {
      // A rejection is the server's reply (or a socket the manager already saw
      // close): the socket is not half-open. Not worth a log line either, which
      // would itself become something to ship.
    } finally {
      clearTimeout(timer);
    }
    this.missedHeartbeats = 0;
  }

  private async missedHeartbeat(): Promise<void> {
    // After stop() the owner disconnects the manager: a reconnect then opens a socket nobody closes.
    if (!this.heartbeatTimer || ++this.missedHeartbeats < MAX_MISSED_HEARTBEATS) return;
    this.missedHeartbeats = 0;
    this.logger.warn(
      `${MAX_MISSED_HEARTBEATS} heartbeats in a row got no reply within ${HEARTBEAT_TIMEOUT_MS / 1000}s: ` +
        `the org connection looks dead${this.opts.reconnect ? ', reconnecting it' : ''}`,
    );
    try {
      await this.opts.reconnect?.();
    } catch {
      // The connection manager logs a failed attempt and retries it itself.
    }
  }

  /** True once log reporting has given up (identity rejection or repeated failure). */
  isLogReportingDisabled(): boolean {
    return this.logReportingDisabled;
  }
}
