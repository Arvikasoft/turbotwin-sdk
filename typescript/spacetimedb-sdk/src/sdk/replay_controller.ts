import {
  ReplayClientMessage,
  type ReplayCaughtUp,
  type ReplayDensityChanged,
  type ReplayDirectionChanged,
  type ReplayEndOfHistory,
  type ReplayError,
  type ReplayHeartbeat,
  type ReplayPaused,
  type ReplayResumed,
  type ReplaySeeked,
  type ReplaySpeedChanged,
  type ReplayStarted,
} from './client_api/types.ts';
import { createDeferred } from './deferred.ts';
import { EventEmitter } from './event_emitter.ts';
import { stdbLogger } from './logger.ts';

export type ReplayStatus =
  | 'idle'
  | 'connecting'
  | 'replaying'
  | 'paused'
  | 'ended'
  | 'error';

export type ReplayDirection = 'forward' | 'backward';

export interface ReplayStartOptions {
  /** Starting timestamp in microseconds since Unix epoch. */
  fromMicros: number;
  /** Absolute playback rate (default `1`). `0` = unpaced. */
  speed?: number;
  /** Playback direction (default `'forward'`). */
  direction?: ReplayDirection;
  /**
   * Temporal resolution percentage (1-100). Controls the density of
   * commits included in replay frames. `100` = full resolution (every
   * commit), lower values skip commits for faster traversal.
   *
   * Default: `100`.
   *
   * The server may deliver fewer rows per frame than the resolution
   * implies when data is thin or query throughput is constrained.
   */
  resolution?: number;
  /**
   * @deprecated Use `resolution` instead. Kept for backward compatibility.
   * If both are specified, `resolution` takes precedence.
   */
  desiredSamplesPerFrame?: number;
  /**
   * Optional procedure-at-session-start authorization. The server invokes the
   * named module procedure (whose declared return type must be the well-known
   * `Spacetimedb::ReplayGrant`) with this caller as `ctx.sender`; its returned
   * grant restricts the session to one table and time window. Procedure
   * failure or a non-ReplayGrant procedure denies the session. Omit to run the
   * session under the caller's ordinary permissions.
   */
  procedure?: {
    /** Name of the authorizing procedure. */
    procedure: string;
    /** BSATN-encoded arguments meeting the procedure's argument schema. */
    args: Uint8Array;
  };
}

export type ReplayEvent =
  | 'started'
  | 'ended'
  | 'speedChanged'
  | 'directionChanged'
  | 'densityChanged'
  | 'paused'
  | 'resumed'
  | 'seeked'
  | 'caughtUp'
  | 'endOfHistory'
  | 'error'
  | 'progress';

/**
 * Internal send/requestId hook provided by `DbConnectionImpl`. Kept minimal
 * so the controller doesn't pull in the full connection type.
 */
export interface ReplayControllerTransport {
  /** TurboTwin: replay control goes in the envelope's `Replay` arm. */
  sendMessage(message: ReplayClientMessage): void;
  nextRequestId(): number;
}

/**
 * Controls a replay session on a connection created with `.withReplay()`.
 *
 * A single `ReplayController` instance is attached to every `DbConnection`,
 * but it only produces useful results on connections where
 * `DbConnectionBuilder.withReplay()` was called — the server will reject
 * replay control messages on a normal connection.
 */
export class ReplayController {
  #transport: ReplayControllerTransport;
  #emitter = new EventEmitter<ReplayEvent>();

  #status: ReplayStatus = 'idle';
  #speed: number = 1;
  #direction: ReplayDirection = 'forward';
  #replayTimeMicros: number | null = null;
  #isAtLiveTail = false;
  #desiredSamplesPerFrame: number | undefined = undefined;

  // Promise resolvers keyed by requestId so control methods can await the
  // corresponding server ack before resolving.
  #pending = new Map<
    number,
    { resolve: () => void; reject: (err: Error) => void }
  >();

  /** @internal */
  constructor(transport: ReplayControllerTransport) {
    this.#transport = transport;
  }

  get status(): ReplayStatus {
    return this.#status;
  }

  get speed(): number {
    return this.#speed;
  }

  get direction(): ReplayDirection {
    return this.#direction;
  }

  get replayTimeMicros(): number | null {
    return this.#replayTimeMicros;
  }

  get isAtLiveTail(): boolean {
    return this.#isAtLiveTail;
  }

  /**
   * The current temporal resolution (1-100). Always defined once a
   * replay session has started (precise mode is always on).
   */
  get resolution(): number {
    return this.#desiredSamplesPerFrame ?? 100;
  }

  /**
   * @deprecated Use `resolution` instead.
   */
  get desiredSamplesPerFrame(): number | undefined {
    return this.#desiredSamplesPerFrame;
  }

  /**
   * Register a listener for a replay event. Returns a disposer that removes
   * the listener when called.
   */
  on(event: ReplayEvent, handler: (...args: any[]) => void): () => void {
    this.#emitter.on(event, handler);
    return () => this.#emitter.off(event, handler);
  }

  /**
   * Remove a previously-registered listener.
   */
  off(event: ReplayEvent, handler: (...args: any[]) => void): void {
    this.#emitter.off(event, handler);
  }

  /**
   * Start the replay. The connection must have been built with
   * `DbConnectionBuilder.withReplay()` and have at least one active
   * subscription. Resolves when the server confirms with `ReplayStarted`.
   *
   * Always sends `StartReplayPrecise` — the server always provides
   * per-row commit timestamps and multi-row batching on the wire.
   */
  start(opts: ReplayStartOptions): Promise<void> {
    const speed = opts.speed ?? 1;
    const direction: ReplayDirection = opts.direction ?? 'forward';
    // Resolve resolution: explicit `resolution` wins, then legacy
    // `desiredSamplesPerFrame`, then default 100.
    const desired = opts.resolution ?? opts.desiredSamplesPerFrame ?? 100;

    const priorStatus = this.#status;
    this.#status = 'connecting';
    this.#speed = speed;
    this.#direction = direction;
    this.#desiredSamplesPerFrame = desired;
    this.#isAtLiveTail = false;

    const started = this.#sendAwait(requestId => {
      this.#transport.sendMessage(
        ReplayClientMessage.StartReplayPrecise({
          requestId,
          fromMicros: BigInt(Math.trunc(opts.fromMicros)),
          speed,
          desiredSamplesPerFrame: desired,
          procedure: opts.procedure,
        } as any)
      );
      // If the caller requested reverse playback, queue a SetReplayDirection
      // immediately after StartReplay (the server always starts forward).
      if (direction === 'backward') {
        void this.setDirection('backward');
      }
    });
    // A start that never reached the server (e.g. no `withReplay()`) must not
    // leave the status at 'connecting'. A server `ReplayError` has already
    // moved it to 'error', which stays.
    started.catch(() => {
      if (this.#status === 'connecting') this.#status = priorStatus;
    });
    return started;
  }

  /**
   * Change playback speed. Absolute value, always `>= 0`. `0` = unpaced.
   */
  setSpeed(speed: number): Promise<void> {
    this.#speed = speed;
    return this.#sendAwait(requestId => {
      this.#transport.sendMessage(
        ReplayClientMessage.SetReplaySpeed({ requestId, speed })
      );
    });
  }

  /**
   * Adjust the temporal resolution at runtime without reconnecting.
   *
   * Resolves when the server acks with `ReplayDensityChanged`. The server
   * may still deliver fewer rows per frame than the supplied value when
   * data is thin or queries are slow.
   */
  setDensity(desiredSamplesPerFrame: number): Promise<void> {
    this.#desiredSamplesPerFrame = desiredSamplesPerFrame;
    return this.#sendAwait(requestId => {
      this.#transport.sendMessage(
        ReplayClientMessage.SetReplayDensity({
          requestId,
          desiredSamplesPerFrame,
        })
      );
    });
  }

  /**
   * Set playback direction.
   */
  setDirection(direction: ReplayDirection): Promise<void> {
    this.#direction = direction;
    const forward = direction === 'forward';
    return this.#sendAwait(requestId => {
      this.#transport.sendMessage(
        ReplayClientMessage.SetReplayDirection({ requestId, forward })
      );
    });
  }

  /**
   * Flip the current playback direction.
   */
  reverse(): Promise<void> {
    return this.setDirection(
      this.#direction === 'forward' ? 'backward' : 'forward'
    );
  }

  /**
   * Pause the replay producer.
   */
  pause(): Promise<void> {
    return this.#sendAwait(requestId => {
      this.#transport.sendMessage(
        ReplayClientMessage.PauseReplay({ requestId })
      );
    });
  }

  /**
   * Resume the replay producer.
   */
  resume(): Promise<void> {
    return this.#sendAwait(requestId => {
      this.#transport.sendMessage(
        ReplayClientMessage.ResumeReplay({ requestId })
      );
    });
  }

  /**
   * Jump the replay cursor to an absolute timestamp (microseconds).
   */
  seek(toMicros: number): Promise<void> {
    return this.#sendAwait(requestId => {
      this.#transport.sendMessage(
        ReplayClientMessage.SetReplayPosition({
          requestId,
          toMicros: BigInt(Math.trunc(toMicros)),
        } as any)
      );
    });
  }

  /**
   * Jump the replay cursor by `deltaMs` milliseconds relative to the current
   * replay time. If the current replay time is unknown, this is a no-op.
   */
  seekBy(deltaMs: number): Promise<void> {
    if (this.#replayTimeMicros == null) {
      return Promise.resolve();
    }
    const target = this.#replayTimeMicros + Math.trunc(deltaMs) * 1000;
    return this.seek(target);
  }

  // =======================================================================
  // Internal handlers invoked by DbConnectionImpl when it sees replay
  // messages from the server.
  // =======================================================================

  /** @internal */
  _handleReplayStarted(msg: ReplayStarted): void {
    const fromMicros = Number(msg.fromMicros as unknown as bigint);
    this.#status = 'replaying';
    this.#speed = msg.speed;
    this.#direction = msg.forward ? 'forward' : 'backward';
    this.#replayTimeMicros = fromMicros;
    this.#isAtLiveTail = false;
    this.#resolvePending(msg.requestId);
    this.#emitter.emit('started', {
      fromMicros,
      speed: msg.speed,
      direction: this.#direction,
    });
  }

  /** @internal */
  _handleReplaySpeedChanged(msg: ReplaySpeedChanged): void {
    this.#speed = msg.speed;
    this.#resolvePending(msg.requestId);
    this.#emitter.emit('speedChanged', msg.speed);
  }

  /** @internal */
  _handleReplayDensityChanged(msg: ReplayDensityChanged): void {
    this.#desiredSamplesPerFrame = msg.desiredSamplesPerFrame;
    this.#resolvePending(msg.requestId);
    this.#emitter.emit('densityChanged', msg.desiredSamplesPerFrame);
  }

  /** @internal */
  _handleReplayDirectionChanged(msg: ReplayDirectionChanged): void {
    this.#direction = msg.forward ? 'forward' : 'backward';
    this.#resolvePending(msg.requestId);
    this.#emitter.emit('directionChanged', this.#direction);
  }

  /** @internal */
  _handleReplaySeeked(msg: ReplaySeeked): void {
    const toMicros = Number(msg.toMicros as unknown as bigint);
    this.#replayTimeMicros = toMicros;
    this.#isAtLiveTail = false;
    this.#resolvePending(msg.requestId);
    this.#emitter.emit('seeked', toMicros);
  }

  /** @internal */
  _handleReplayPaused(msg: ReplayPaused): void {
    this.#status = 'paused';
    this.#resolvePending(msg.requestId);
    this.#emitter.emit('paused');
  }

  /** @internal */
  _handleReplayResumed(msg: ReplayResumed): void {
    this.#status = 'replaying';
    this.#resolvePending(msg.requestId);
    this.#emitter.emit('resumed');
  }

  /** @internal */
  _handleReplayCaughtUp(msg: ReplayCaughtUp): void {
    const replayMicros = Number(msg.replayTimeMicros as unknown as bigint);
    this.#replayTimeMicros = replayMicros;
    this.#isAtLiveTail = true;
    this.#emitter.emit('caughtUp', replayMicros);
  }

  /** @internal */
  _handleReplayHeartbeat(msg: ReplayHeartbeat): void {
    // Server-authoritative replay-time position, sent when replay time
    // moved past a stretch of history with no `TransactionUpdate`
    // (dry periods — no writes to subscribed tables).
    // Updates the local replay clock so UIs driven by `replayTimeMicros`
    // keep moving even when rows/s is zero.
    const replayMicros = Number(msg.replayTimeMicros as unknown as bigint);
    this.#replayTimeMicros = replayMicros;
    this.#emitter.emit('progress', replayMicros);
  }

  /** @internal */
  _handleReplayEndOfHistory(msg: ReplayEndOfHistory): void {
    const replayMicros = Number(msg.replayTimeMicros as unknown as bigint);
    this.#replayTimeMicros = replayMicros;
    this.#status = 'ended';
    this.#emitter.emit('endOfHistory', replayMicros);
    this.#emitter.emit('ended', { reason: 'endOfHistory' });
  }

  /** @internal */
  _handleReplayError(msg: ReplayError): void {
    const error = new Error(msg.message);
    this.#status = 'error';
    this.#rejectPending(msg.requestId, error);
    this.#emitter.emit('error', error);
    this.#emitter.emit('ended', { reason: 'error', error });
  }

  /** @internal */
  _disconnect(): void {
    // Reject any outstanding control promises so callers don't hang.
    const err = new Error('Replay connection disconnected');
    for (const { reject } of this.#pending.values()) {
      reject(err);
    }
    this.#pending.clear();
    if (this.#status !== 'ended' && this.#status !== 'error') {
      this.#status = 'idle';
    }
  }

  // =======================================================================
  // Internals
  // =======================================================================

  #sendAwait(send: (requestId: number) => void): Promise<void> {
    const { promise, resolve, reject } = createDeferred<void>();
    const requestId = this.#transport.nextRequestId();
    this.#pending.set(requestId, { resolve, reject });
    try {
      send(requestId);
    } catch (e) {
      this.#pending.delete(requestId);
      reject(e as Error);
    }
    return promise;
  }

  #resolvePending(requestId: number): void {
    const entry = this.#pending.get(requestId);
    if (!entry) {
      stdbLogger(
        'trace',
        () => `ReplayController: no pending promise for requestId=${requestId}`
      );
      return;
    }
    this.#pending.delete(requestId);
    entry.resolve();
  }

  #rejectPending(requestId: number, err: Error): void {
    const entry = this.#pending.get(requestId);
    if (!entry) return;
    this.#pending.delete(requestId);
    entry.reject(err);
  }
}
