/**
 * AgentRunner - Orchestrates agent lifecycle, connections, and health monitoring
 *
 * Handles the boilerplate of connecting to Spacetime, joining multiplayer,
 * instantiating agents, running a health server, and graceful shutdown.
 *
 * Usage:
 *   const runner = AgentRunner.fromEnv();
 *   runner.register((connections, config) => new MyAgent(connections));
 *   await runner.start();
 */

import {
  ConnectionManager,
  deployedOptionalModules,
  OnDemandSubscription,
  projectIdOfDatabase,
  telemetryTableNamesWithoutValues,
  TELEMETRY_TABLE_NAMES,
  type SdkConfig,
  type SpacetimeConnections,
  type ExternalModuleBinding,
  type PresenceStateRow,
} from '@turbotwin/sdk';
import type { BaseAgent } from './base-agent.js';
import type { TtsModel, TtsVoice } from './tts-openai.js';
import { Logger, type LogLevel } from './logger.js';
import { joinMultiplayer, stopHeartbeat, getAgentPresenceId, getOnlinePlayers } from './multiplayer.js';
import { HealthServer, type HealthStatus } from './health-server.js';
import { loadConfigFileOrEnv, configToRunnerConfig } from './config-file.js';
import { disposeUserTokenManager } from './user-tokens.js';
import { forgetTurnWatermarks } from './tools/edit-provenance.js';
import { ServiceRuntime } from '@turbotwin/sdk/service';

/**
 * How long to collect module reconnects before restarting agents once.
 * A 1006 blip drops all module sockets together; their reconnects land within
 * a second or two of each other. See AgentRunner.scheduleAgentRestart.
 */
const RECONNECT_RESTART_WINDOW_MS = 1_000;

/** Per-step bound during teardown; see AgentRunner.withShutdownTimeout. */
const SHUTDOWN_STEP_TIMEOUT_MS = 3_000;
/** How long a reconnect restart waits for chat turns in flight before it stops the agent. */
const RESTART_IDLE_WAIT_MS = 30_000;

/** How long the turns in flight get to finish at shutdown; see BaseAgent.drain. */
const SHUTDOWN_DRAIN_MS = 120_000;

/**
 * Hard cap on the whole shutdown (the drain, then the teardown steps); see
 * AgentRunner.stopAndExit. The orchestrator's grace period after SIGTERM must
 * be longer, or it kills the process mid-drain.
 */
const SHUTDOWN_WATCHDOG_MS = SHUTDOWN_DRAIN_MS + 15_000;

/** How long a new instance waits for its predecessor's shutdown; see AgentRunner.waitForSingleInstance. */
const PREDECESSOR_WAIT_MS = SHUTDOWN_DRAIN_MS + 30_000;

/**
 * /health turns unhealthy once the org connection has been down this long. A
 * liveness probe (for example period 30 s, failure threshold 3) then restarts
 * the container about 90 s later.
 * It cannot tell a stuck client from a server outage, so an outage over 5 min
 * restarts every AgentRunner container about every 6.5 min, and each restart
 * starts the reconnect backoff over.
 */
const ORG_DOWN_UNHEALTHY_MS = 5 * 60_000;

/**
 * Configuration for AgentRunner
 */
export interface AgentRunnerConfig {
  stdbUri: string;
  stdbToken: string;
  modules: {
    core: string;
    telemetry: string;
    memory?: string;
    multiplayer?: string;
    org?: string;
  };
  /**
   * External / customer modules to register with the ConnectionManager so they
   * are connected + reconnected like builtins (e.g. a customer's own module).
   * Bindings (`DbConnectionClass` + `tables`) are injected by the consumer because
   * they are not bundled in the SDK. The db name can be overridden per-module via
   * `connection.modules.<name>` in turbotwin-agent.json.
   */
  externalModules?: ExternalModuleBinding[];
  /**
   * Per-module subscription table overrides, forwarded to `SdkConfig`
   * (`stdbCoreTables` and friends). Omit a module to subscribe to every generated
   * table, its default. Telemetry is the exception: its default leaves out the
   * value tables (`TELEMETRY_TABLE_NAMES`), which BaseAgent subscribes only
   * while a tool call reads them. List them here to keep them subscribed all
   * the time (an agent that reacts to each reading).
   *
   * `AgentRunner` builds its `SdkConfig` internally, so before this existed the
   * SDK's escape hatch was unreachable for every AgentRunner consumer — the only
   * way to narrow a subscription was to construct a `ConnectionManager` yourself
   * and inject it. That matters because a subscribe batch fails WHOLE: one table
   * the live db lacks blinds the agent to every table in that module, and the
   * self-heal retry loops on the same bad list. Narrowing is the client-side way
   * out while the module gets republished.
   */
  moduleTables?: {
    core?: string[];
    telemetry?: string[];
    memory?: string[];
    multiplayer?: string[];
    org?: string[];
  };
  /**
   * Stable, unique-per-deployment service identity. Used as the duplicate-instance
   * watcher key (rolling-deploy detection) and for health/log reporting. Should
   * NOT be branded — keep this internal-stable (e.g. `onboarding-agent-prod`).
   */
  serviceName: string;
  /**
   * User-visible chat label / multiplayer presence display name. Free to be
   * branded per-customer (e.g. `Acme Orientation Guide`). Falls back to
   * `serviceName` if unset, so existing callers that don't set it keep their
   * current behavior.
   */
  displayName?: string;
  serviceId?: number;
  avatarColor?: string;
  agentType?: string;
  projectId?: string;
  /** Bare project slug (the org module's `Project.project_name` meter key). */
  project?: string;
  /** Org slug used in db names (`{org}-{project}-core`) — enables the
   *  presence-based caller→project resolver for org-wide agents. */
  org?: string;
  openaiApiKey: string;
  openaiModel?: string;
  /**
   * Which key `openaiApiKey` is (platform or bring-your-own). Normally injected by
   * the org module's deploy path as `TT_LLM_KEY_SOURCE=byok` when the org
   * supplied its own OPENAI_API_KEY (its provenance recorded server-side) — agents
   * forward it into `LLMConfig.llmKeySource`, which skips the AI credits
   * throttle and marks usage deltas. Self-declared here, but toothless to
   * lie about: the org module's metering hard gate re-checks the provenance
   * record and demotes uncorroborated `byok` claims to platform (billed).
   */
  llmKeySource?: 'platform' | 'byok';
  /**
   * Model for an agent's import-mapping workload. Separate from `openaiModel`
   * on purpose: a structured-output workload may want a different model than
   * chat. Unset leaves the choice to the agent.
   */
  importMappingModel?: string;
  /** OpenAI TTS — optional; defaults off unless `enabled` in config or TTS_ENABLED=true */
  tts?: {
    enabled: boolean;
    apiKey: string;
    model: TtsModel;
    voice: TtsVoice;
  };
  healthPort?: number;
  logLevel?: string;
}

/**
 * What `configOverrides` may set: any `AgentRunnerConfig` field, and inside
 * `tts` any subset, so an agent can pin `enabled` and its key and leave
 * `model` and `voice` to the config file or the SDK default.
 */
export type AgentRunnerConfigOverrides = Omit<Partial<AgentRunnerConfig>, 'tts'> & {
  tts?: Partial<NonNullable<AgentRunnerConfig['tts']>>;
};

/**
 * Factory function that creates a BaseAgent from connections and config
 */
export type AgentFactory = (connections: SpacetimeConnections, config: AgentRunnerConfig) => BaseAgent;

/**
 * Options for AgentRunner construction
 */
export interface AgentRunnerOptions {
  /** Provide an existing ConnectionManager instead of creating a new one */
  connectionManager?: ConnectionManager;
  /**
   * External / customer modules to register and manage (connect + reconnect)
   * alongside the builtins. Bindings are injected here because they live in the
   * consumer repo, not the SDK. The db name falls back to each binding's
   * `moduleName`, overridable via `connection.modules.<name>` in the config file.
   */
  externalModules?: ExternalModuleBinding[];
  /**
   * Default true: this runner is the process. False: one of several runners in
   * one process (one org each). The runner then starts no health server, installs
   * no SIGINT/SIGTERM or crash handlers, captures and ships no logs, and never
   * calls `process.exit`: when a newer instance of this agent shows up it stops
   * itself and calls `onYield`. The host owns signals, health and exit, and builds
   * a new AgentRunner for each claim (a stopped runner does not start again). Let
   * the runner own its ConnectionManager (no `connectionManager`): only an owned
   * one gets the reconnect handler that rejoins and rebinds the duplicate watcher.
   */
  ownsProcess?: boolean;
  /** `ownsProcess: false` only: called after the runner stopped because a newer instance took over. */
  onYield?: (reason: string) => void;
}

/**
 * Orchestrates the full agent lifecycle:
 * health server → connect → instantiate agents → startEarly → wait for a predecessor →
 * join multiplayer → start agents → signal handlers
 */
export class AgentRunner {
  private config: AgentRunnerConfig;
  private factories: AgentFactory[] = [];
  private agents: BaseAgent[] = [];
  private _connectionManager: ConnectionManager | null = null;
  /** The telemetry value tables, when this runner left them out of its standing subscription. */
  private telemetryValues: OnDemandSubscription | null = null;
  private _externalConnectionManager: ConnectionManager | null;
  private connections: SpacetimeConnections | null = null;
  private healthServer: HealthServer | null = null;
  /**
   * Heartbeat + log shipping. Shared with non-agent containers via
   * `@turbotwin/sdk/service` so the hardening (await-the-reducer-call, report
   * back-off, crash flush) can't drift between them.
   */
  private runtime: ServiceRuntime;
  private logger: Logger;
  private isShuttingDown = false;
  private initialized = false;
  /** Set once start() has waited for a predecessor and joined. Before that a reconnect leaves the join to start(). */
  private joined = false;
  private duplicateWatcherCleanup: (() => void) | null = null;
  /** Cap on the wait for in-flight turns before a reconnect restart; a field so tests can shorten it. */
  private restartIdleWaitMs = RESTART_IDLE_WAIT_MS;
  /** Reconnect-triggered restarts: see scheduleAgentRestart. */
  private restartTimer: ReturnType<typeof setTimeout> | null = null;
  private restartQueue: Promise<void> = Promise.resolve();
  private pendingReconnects = new Set<string>();
  private readonly ownsProcess: boolean;
  private readonly onYield?: (reason: string) => void;

  constructor(config: AgentRunnerConfig, options?: AgentRunnerOptions) {
    this.config = config;
    this._externalConnectionManager = options?.connectionManager ?? null;
    this.ownsProcess = options?.ownsProcess ?? true;
    // Several runners share one process log: each line names its runner's org.
    // BaseAgent's own console lines (`[agent-sdk] <agent name>`) do not go through this logger, so they carry no org.
    this.logger = new Logger(
      (config.logLevel as LogLevel) ?? 'info',
      !this.ownsProcess && config.org ? `[org=${config.org}] ` : '',
    );
    this.onYield = options?.onYield;
    this.runtime = new ServiceRuntime({
      serviceId: config.serviceId,
      ownsProcess: this.ownsProcess,
      // Lazy: the org connection doesn't exist until start() connects.
      getReducers: () => (this.connections?.org?.reducers as never) ?? undefined,
      // Only a socket the manager still thinks is up: once an attempt failed, its backoff retries.
      reconnect: () => this._connectionManager?.isModuleConnected('org') && this._connectionManager.manualReconnect('org'),
      getHealth: () => this.getHealthStatus(),
      logger: this.logger,
    });
  }

  /**
   * Create an AgentRunner from a turbotwin-agent.json config file.
   * Falls back to SERVICE_CONFIG_JSON env var when the file doesn't exist
   * (e.g. when deployed as a container app through the platform).
   */
  static fromConfigFile(
    path: string,
    options?: AgentRunnerOptions & { configOverrides?: AgentRunnerConfigOverrides },
  ): AgentRunner {
    const loaded = loadConfigFileOrEnv(path);

    if (!loaded) {
      throw new Error(
        `Config not found: no file at '${path}' and no SERVICE_CONFIG_JSON env var.\n` +
          `Either provide a turbotwin-agent.json config file, or deploy through the platform ` +
          `(which injects SERVICE_CONFIG_JSON automatically).`,
      );
    }

    const runnerConfig = configToRunnerConfig(loaded, options?.configOverrides);

    // External/customer modules: bindings are injected via options (they can't
    // live in JSON), but the db name may be overridden per-module via
    // connection.modules.<name> in the config file (injected value is the fallback).
    if (options?.externalModules?.length) {
      const moduleOverrides = (loaded.connection?.modules ?? {}) as Record<string, string>;
      runnerConfig.externalModules = options.externalModules.map((m) => ({
        ...m,
        moduleName: moduleOverrides[m.name] ?? m.moduleName,
      }));
    }

    return new AgentRunner(runnerConfig, { connectionManager: options?.connectionManager });
  }

  /**
   * @deprecated Use `fromConfigFile()` instead. All config formats (V2, legacy V1,
   * flat SERVICE_CONFIG_JSON) are auto-normalized by `fromConfigFile()`.
   */
  static fromEnv(options?: AgentRunnerOptions & { configOverrides?: AgentRunnerConfigOverrides }): AgentRunner {
    // Delegate to fromConfigFile which handles SERVICE_CONFIG_JSON fallback
    return AgentRunner.fromConfigFile('./turbotwin-agent.json', options);
  }

  /**
   * Register an agent factory. Agents are instantiated during start().
   */
  register(factory: AgentFactory): this {
    this.factories.push(factory);
    return this;
  }

  /**
   * Get the runner config
   */
  getConfig(): AgentRunnerConfig {
    return this.config;
  }

  /**
   * Get the current connections (available after start())
   */
  getConnections(): SpacetimeConnections | null {
    return this.connections;
  }

  /**
   * Get the ConnectionManager (available after start())
   */
  getConnectionManager(): ConnectionManager | null {
    return this._connectionManager;
  }

  /**
   * Start the runner: health server → connect → instantiate agents → startEarly →
   * wait for a predecessor → join multiplayer → start agents
   */
  async start(): Promise<void> {
    if (this.isShuttingDown) return; // stopped runners stay stopped
    // Initialize log capture before anything else so all startup output is captured
    this.runtime.captureLogs();

    this.logger.info('AgentRunner starting...', {
      serviceName: this.config.serviceName,
      stdbUri: this.config.stdbUri,
      modules: this.config.modules,
      agentCount: this.factories.length,
    });

    // Start health server FIRST so container probes pass during initialization.
    // Azure Container Apps (and similar) probe the target port immediately;
    // if nothing is listening the container gets killed before it can connect.
    // Only create once — on retry the existing server keeps running. A host
    // that runs several runners serves one health endpoint of its own.
    if (this.ownsProcess && !this.healthServer) {
      const healthPort = this.config.healthPort ?? 3000;
      this.healthServer = new HealthServer(() => {
        const { status, timestamp } = this.getHealthStatus();
        return { status, timestamp };
      });
      this.healthServer.start(healthPort);
    }

    // A project's telemetry database may not exist yet: with the org connected,
    // connect without it and open it once the org lists it (openDeployedTelemetry).
    const named = this.config.modules;
    const telemetryAfterOrg = !this._externalConnectionManager && !!(named.core && named.telemetry && named.org);

    // Use external or create new ConnectionManager
    if (this._externalConnectionManager) {
      this._connectionManager = this._externalConnectionManager;
    } else {
      const sdkConfig: SdkConfig = {
        stdbUri: this.config.stdbUri,
        stdbCoreModule: this.config.modules.core,
        stdbTelemetryModule: telemetryAfterOrg ? '' : this.config.modules.telemetry,
        stdbMemoryModule: this.config.modules.memory ?? '',
        stdbMultiplayerModule: this.config.modules.multiplayer ?? '',
        stdbToken: this.config.stdbToken,
        stdbOrgModule: this.config.modules.org,
        // Undefined per module = the SDK's default (every generated table).
        stdbCoreTables: this.config.moduleTables?.core,
        // Telemetry: not the value tables. Each reading rewrites a row there, so a
        // standing subscription is a stream that never stops; the agents subscribe
        // them while a tool call needs them (this.telemetryValues, below).
        stdbTelemetryTables: this.config.moduleTables?.telemetry ?? telemetryTableNamesWithoutValues(),
        stdbMemoryTables: this.config.moduleTables?.memory,
        stdbMultiplayerTables: this.config.moduleTables?.multiplayer,
        stdbOrgTables: this.config.moduleTables?.org,
      };

      this._connectionManager = new ConnectionManager(sdkConfig, this.logger);
      if (this.config.modules.telemetry && !this.config.moduleTables?.telemetry) {
        this.telemetryValues = new OnDemandSubscription(
          () => this.connections?.telemetry,
          TELEMETRY_TABLE_NAMES.map((t) => `SELECT * FROM ${t}`),
          { warn: (m) => this.logger.warn(m) },
        );
      }

      // Register reconnect handler (only when we own the ConnectionManager).
      // Restart agents on a MULTIPLAYER reconnect only. Agent event handlers
      // bind to a specific db instance and are orphaned when that connection is
      // replaced, but on these connections every such binding is multiplayer's:
      // `my_chat_messages` (BaseAgent), `tts_cache` (AgentTts), `presence_state`
      // (rebound explicitly below), and `my_user_token_grants` (self-healing —
      // UserTokenManager.ensureAttached). The org module's `service_projects`
      // handler likewise re-attaches itself on its owner's periodic sweep,
      // and core/telemetry carry no handler at all — tools resolve `connections.x`
      // per call rather than capturing it (see createTwinTools), so a swapped
      // connection is picked up without a restart.
      //
      // Restarting on those modules was pure cost: a restart kills the in-flight
      // call, and coalescing a storm into ONE restart doesn't help when one
      // restart is already enough to drop the user's answer. Reported from the
      // field by an SDK consumer.
      this._connectionManager.onReconnect(async (moduleName) => {
        if (!this.connections) return;
        // Still waiting for a predecessor: joining or restarting agents now
        // would start them while the old instance drains. start() joins after the wait.
        if (!this.joined) return;
        if (moduleName !== 'multiplayer') {
          this.logger.debug(`${moduleName} reconnected; no agent restart needed`);
          return;
        }

        this.logger.info('Multiplayer reconnected, rejoining session...');
        const presenceId = await this.joinMultiplayerSession();

        // The watcher's onInsert/onUpdate handlers were bound to the db that just
        // died. Rebind them to the replacement, or a later rolling deploy goes
        // undetected and the old + new instance both answer every message.
        this.duplicateWatcherCleanup?.();
        this.duplicateWatcherCleanup = null;
        this.startDuplicateWatcher(presenceId);

        this.scheduleAgentRestart(moduleName);
      });
    }

    // Register external/customer modules before connecting so they're managed
    // (connect + reconnect) like builtins. Works for both the owned and the
    // externally-supplied ConnectionManager; the collision guard makes a repeat
    // registration a safe no-op.
    for (const ext of this.config.externalModules ?? []) {
      this._connectionManager.registerExternalModule(ext);
    }

    // Connect to Spacetime
    const manager = this._connectionManager;
    const connections = await manager.connect();
    // stop() ran during the connect: it found nothing to tear down yet.
    if (this.isShuttingDown) {
      manager.disconnect();
      return;
    }
    this.connections = connections;
    if (telemetryAfterOrg) {
      await this.openDeployedTelemetry(manager, connections);
      if (this.isShuttingDown) {
        manager.disconnect();
        return;
      }
    }

    // Start log reporting as soon as org connection is up — captures multiplayer/agent startup failures
    if (this.config.serviceId === undefined) {
      this.logger.info('Log/health reporting disabled (no serviceId configured)');
    } else if (!this.connections?.org) {
      this.logger.warn('Log/health reporting skipped: org module not connected. Configure modules.org to enable.');
    }
    this.runtime.startLogReporting();

    // Warn if no LLM API key is configured (agents will fail to construct)
    if (!this.config.openaiApiKey) {
      this.logger.error(
        'OPENAI_API_KEY is not set — agents requiring an LLM will fail to start. Set it in deployment env vars or config file.',
      );
    }

    // Instantiate agents from factories
    for (const factory of this.factories) {
      try {
        const agent = factory(connections, this.config);
        if (this.telemetryValues) agent.useTelemetryValuesOnDemand(this.telemetryValues);
        this.agents.push(agent);
      } catch (error) {
        const msg = error instanceof Error ? error.message : String(error);
        this.logger.error(`Failed to create agent from factory: ${msg}`);
      }
    }

    // Work that needs no presence starts now, not after the wait below.
    // A copy: stop() replaces this.agents, and an agent it stopped stays stopped.
    const agents = [...this.agents];
    for (const agent of agents) {
      if (this.isShuttingDown) return;
      try {
        await agent.startEarly();
      } catch (error) {
        this.logger.error(`Failed to start early work of agent: ${agent.getStatus().name}`, {
          error: error instanceof Error ? `${error.message}\n${error.stack ?? ''}` : String(error),
        });
      }
    }

    // On a redeploy the old instance may still be draining its turns. Wait for
    // it before joining, so the two never answer the same message.
    await this.waitForSingleInstance();
    if (this.isShuttingDown) return;

    // Join multiplayer
    const presenceId = await this.joinMultiplayerSession();
    if (this.isShuttingDown) {
      // stop() may have run before the join started its heartbeat.
      stopHeartbeat(connections);
      return;
    }
    this.joined = true;
    if (presenceId) {
      const onlinePlayers = getOnlinePlayers(connections);
      this.logger.info('Online players:', {
        count: onlinePlayers.length,
        players: onlinePlayers.map((p) => ({ name: p.displayName, type: p.actorType })),
      });
    }

    // Start all agents
    for (const agent of agents) {
      if (this.isShuttingDown) return;
      try {
        await agent.start();
        this.logger.info(`Started agent: ${agent.getStatus().name}`);
      } catch (error) {
        // Raw Error serializes to {} in the log pipeline — flatten it so the
        // failure is actually diagnosable from the service log.
        this.logger.error(`Failed to start agent: ${agent.getStatus().name}`, {
          error: error instanceof Error ? `${error.message}\n${error.stack ?? ''}` : String(error),
        });
      }
    }

    // Never a watcher or heartbeat after stop().
    if (this.isShuttingDown) return;

    // Watch for a newer instance replacing us (rolling deploy).
    // If another presence with our name appears, shut down gracefully. A reconnect
    // since the join may have installed one already; never keep two.
    this.duplicateWatcherCleanup?.();
    this.duplicateWatcherCleanup = null;
    this.startDuplicateWatcher(presenceId);

    // Start health reporting to org module if serviceId is configured
    this.runtime.startHeartbeat();

    // Register signal handlers (the host's job when it runs several runners)
    if (this.ownsProcess) {
      const shutdown = () => this.stopAndExit('signal');
      process.on('SIGINT', shutdown);
      process.on('SIGTERM', shutdown);
    }

    // Push logs on unhandled errors so crash context is visible in the dashboard (no-op without ownsProcess)
    this.runtime.installCrashHandlers();

    this.initialized = true;
    this.logger.info(`AgentRunner online! ${this.agents.length} agents active.`);
  }

  /**
   * Stop, then exit — with a hard watchdog so a wedged teardown step cannot keep
   * the process alive until the orchestrator SIGKILLs it. A SIGKILLed container
   * mid-turn is what leaves `putWrites` landed with no successor `put`, and a
   * restart loop is what puts two instances in one multiplayer session.
   *
   * The timer is `unref`'d: a clean stop exits immediately rather than lingering
   * for the full timeout, and an unref'd timer still fires whenever the loop is
   * alive — precisely the stuck case.
   */
  private stopAndExit(reason: string): void {
    const watchdog = setTimeout(() => {
      this.logger.error(`Shutdown (${reason}) exceeded ${SHUTDOWN_WATCHDOG_MS}ms — forcing exit`);
      process.exit(0);
    }, SHUTDOWN_WATCHDOG_MS);
    watchdog.unref();

    void this.stop()
      .catch((e) => this.logger.error(`Shutdown (${reason}) failed: ${e}`))
      .then(() => {
        clearTimeout(watchdog);
        process.exit(0);
      });
  }

  /**
   * Bound one teardown step. Beyond tidiness this guarantees later steps are
   * REACHED when an earlier one stalls — `disconnect()` in particular, which is
   * what clears the timers that would otherwise hold the event loop open — and
   * turns an opaque hang into a named cause in the log.
   */
  private async withShutdownTimeout(label: string, fn: () => Promise<unknown>): Promise<void> {
    let timer: NodeJS.Timeout | undefined;
    try {
      await Promise.race([
        fn(),
        new Promise<void>((resolve) => {
          timer = setTimeout(() => {
            this.logger.warn(`Shutdown step "${label}" exceeded ${SHUTDOWN_STEP_TIMEOUT_MS}ms — moving on`);
            resolve();
          }, SHUTDOWN_STEP_TIMEOUT_MS);
        }),
      ]);
    } catch (error) {
      this.logger.error(`Shutdown step "${label}" failed`, error);
    } finally {
      if (timer) clearTimeout(timer);
    }
  }

  /**
   * Stop the runner: drain agents → stop agents → disconnect → stop health server.
   * Also ends a start() still in progress. A stopped runner does not start again.
   */
  async stop(): Promise<void> {
    if (this.isShuttingDown) return;
    this.isShuttingDown = true;

    this.logger.info('AgentRunner shutting down...');

    // Stop duplicate watcher, then heartbeat + log reporting (with a final flush
    // that captures shutdown messages before we disconnect).
    this.duplicateWatcherCleanup?.();
    this.duplicateWatcherCleanup = null;

    // Drop any pending reconnect restart, and let an in-flight pass drain — otherwise
    // it races us and calls agent.start() on agents we are about to tear down.
    if (this.restartTimer) {
      clearTimeout(this.restartTimer);
      this.restartTimer = null;
    }
    await this.withShutdownTimeout('restartQueue', () =>
      this.restartQueue.catch(() => {
        /* already logged */
      }),
    );

    // Let the turns in flight finish before anything they use is torn down. The
    // drain bounds itself; what it leaves goes to the next instance, which waits for us.
    await Promise.all(
      this.agents.map((agent) =>
        agent.drain(SHUTDOWN_DRAIN_MS).catch((error) => this.logger.error(`Drain failed: ${agent.getStatus().name}`, error)),
      ),
    );

    // runtime.stop() flushes logs via the reportServiceLogs reducer — a network
    // round-trip with no timeout of its own.
    await this.withShutdownTimeout('runtime.stop', () => this.runtime.stop());

    // Stop all agents
    for (const agent of this.agents) {
      const name = agent.getStatus().name;
      await this.withShutdownTimeout(`agent.stop(${name})`, async () => {
        await agent.stop();
        this.logger.info(`Stopped agent: ${name}`);
      });
    }
    this.agents = [];
    this.telemetryValues?.release();

    // No leave_session: a replacement shares our presence row (one per identity),
    // and leave_session would mark it offline too. Closing our socket is enough:
    // client_disconnected cleans up this connection only, and the whole presence
    // only when no other socket of it is open.
    // Forget this runner's per-process state: presence, user-token relay, undo marks.
    if (this.connections) {
      stopHeartbeat(this.connections);
      disposeUserTokenManager(this.connections);
      forgetTurnWatermarks(this.connections);
    }

    // Disconnect
    if (this._connectionManager) {
      this._connectionManager.disconnect();
    }
    this.connections = null;
    this._connectionManager = null;

    // Stop health server
    if (this.healthServer) {
      await this.withShutdownTimeout('healthServer.stop', () => this.healthServer!.stop());
    }

    this.logger.info('AgentRunner shutdown complete');
  }

  /**
   * Wait for an older instance of this agent to finish, before we join. A
   * replacement reuses the service identity and so its presence row: the old
   * instance shows as a `presence_client` socket on that row that is not ours
   * (rows are looked up by identity, as our presence id is not known before we
   * register). Another identity under our name counts too. Polls every 2 s, up
   * to PREDECESSOR_WAIT_MS, then goes on with a warning.
   *
   * This relies on /health passing while we are 'starting': the orchestrator
   * sends the old revision SIGTERM only once this one is ready. With a strict
   * readiness probe every deploy would wait the full cap.
   */
  private async waitForSingleInstance(): Promise<void> {
    const myName = this.presenceName;
    const first = this.livePredecessor();
    if (!first) return;

    this.logger.warn(`Old "${myName}" instance still live (${first}). Waiting for it to finish before starting agents...`);

    const POLL_MS = 2_000;
    for (let waited = POLL_MS; waited <= PREDECESSOR_WAIT_MS; waited += POLL_MS) {
      await new Promise((r) => setTimeout(r, POLL_MS));
      if (this.isShuttingDown) return;
      if (!this.livePredecessor()) {
        this.logger.info(`Old "${myName}" instance disconnected after ${waited}ms — proceeding`);
        return;
      }
    }

    this.logger.warn(
      `Old "${myName}" instance still live after ${PREDECESSOR_WAIT_MS}ms (${this.livePredecessor()}) — proceeding anyway. ` +
        `Its duplicate watcher sees our socket and shuts it down.`,
    );
  }

  /** What shows an older instance of this agent is still connected, or null when nothing does. */
  private livePredecessor(): string | null {
    const mp = this.connections?.multiplayer;
    const me = mp?.identity;
    if (!mp || !me) return null;
    try {
      for (const p of mp.db.presence_state.iter()) {
        if (p.userIdentity.isEqual(me)) {
          // A full scan of presence_client: a few rows per online user, read
          // only while a new instance waits for its predecessor.
          for (const c of mp.db.presence_client.iter()) {
            if (c.presenceId === p.presenceId && !c.connectionId.isEqual(mp.connectionId)) {
              return `socket ${c.connectionId.toHexString()} on our presence ${p.presenceId}`;
            }
          }
        } else if (p.isConnected && p.displayName === this.presenceName) {
          return `presence ${p.presenceId} under our name`;
        }
      }
    } catch {
      // Cache not readable: nothing to wait for.
    }
    return null;
  }

  /**
   * Coalesce reconnect-triggered agent restarts into a single, non-overlapping pass.
   *
   * A code=1006 blip drops every module socket at once and ConnectionManager schedules
   * an independent reconnect per module, so this is called N times in quick succession.
   * Restarting per-module would interleave N `stop()`→`start()` sequences on the *same*
   * agent instance: a subclass whose `running` guard flips after an `await` then lets two
   * overlapping `start()`s through, giving duplicate subprocesses and duplicate Spacetime
   * handlers — every message answered twice.
   *
   * The timer collects a storm into one restart (fixed window from the FIRST reconnect —
   * deliberately not a resetting debounce, which a slow staggered storm could defer
   * indefinitely). The promise chain guarantees a pass never overlaps itself even if a
   * reconnect lands mid-restart.
   */
  private scheduleAgentRestart(moduleName: string): void {
    this.pendingReconnects.add(moduleName);

    // A pass is already scheduled — it will pick this module up too.
    if (this.restartTimer) return;

    this.restartTimer = setTimeout(() => {
      this.restartTimer = null;
      const modules = [...this.pendingReconnects].join(', ');
      this.pendingReconnects.clear();
      this.restartQueue = this.restartQueue
        .then(() => this.restartAgents(modules))
        .catch((e) => this.logger.error(`Agent restart pass failed: ${e}`));
    }, RECONNECT_RESTART_WINDOW_MS);
  }

  private async restartAgents(reason: string): Promise<void> {
    if (this.isShuttingDown) return;

    for (const agent of this.agents) {
      try {
        // A turn cut off by stop() loses its answer. The tool that asked for the
        // reconnect returned before this pass runs, so its own turn is not waiting on us.
        if (!(await agent.waitIdle(this.restartIdleWaitMs))) {
          this.logger.warn(
            `Restarting ${agent.getStatus().name} after ${reason} reconnect with work still running after ${this.restartIdleWaitMs / 1000}s`,
          );
        }
        await agent.stop();
        await agent.start();
        this.logger.info(`Restarted agent after ${reason} reconnect: ${agent.getStatus().name}`);
      } catch (error) {
        this.logger.error(`Failed to restart agent after ${reason} reconnect: ${agent.getStatus().name}`, error);
      }
    }
  }

  /**
   * Watch for a newer agent instance with the same name appearing.
   * During rolling deploys, the new container connects before the old one
   * gets SIGTERM'd (30-60s delay). This watcher detects the new presence
   * and triggers a graceful shutdown immediately, preventing duplicate
   * responses during the overlap window.
   */
  private startDuplicateWatcher(myPresenceId: bigint | null): void {
    if (!myPresenceId || !this.connections?.multiplayer) return;

    const db = this.connections.multiplayer.db;
    const myName = this.presenceName;

    const yieldTo = (reason: string) => {
      this.logger.warn(`${reason} Shutting down to prevent duplicate responses.`);
      if (this.ownsProcess) return this.stopAndExit('replaced by newer instance');
      // In a host: stop this runner only, once; the host decides what happens next.
      if (this.isShuttingDown) return;
      void this.stop()
        .catch((e) => this.logger.error(`Shutdown (replaced by newer instance) failed: ${e}`))
        .then(() => this.onYield?.(reason));
    };

    const isNewerPeer = (row: PresenceStateRow): boolean => {
      if (row.presenceId === myPresenceId) return false;
      if (!row.isConnected || row.displayName !== myName) return false;
      // Only agents (not players who happen to share the name)
      return row.actorType?.tag === 'Agent';
    };

    const handler = (_ctx: unknown, row: PresenceStateRow) => {
      if (!isNewerPeer(row)) return;
      yieldTo(`Newer "${myName}" instance detected (presenceId=${row.presenceId}).`);
    };

    db.presence_state.onInsert(handler);

    // Also check onUpdate — the new instance's presence may already exist
    // (reusing identity) and transition from isConnected=false to true
    const updateHandler = (_ctx: unknown, _oldRow: PresenceStateRow, newRow: PresenceStateRow) => {
      if (!isNewerPeer(newRow)) return;
      yieldTo(`Newer "${myName}" instance reconnected (presenceId=${newRow.presenceId}).`);
    };

    db.presence_state.onUpdate(updateHandler);

    // A replacement that reuses our service identity reuses our presence ROW, so
    // the handlers above never see it. It shows as a new socket on that row.
    // Our own socket id is read per event: a reconnect gives us a new one.
    type ClientInsert = Parameters<typeof db.presence_client.onInsert>[0];
    const clientHandler: ClientInsert = (_ctx, client) => {
      if (client.presenceId !== myPresenceId) return;
      const mine = this.connections?.multiplayer?.connectionId;
      if (!mine || client.connectionId.isEqual(mine)) return;
      yieldTo(`Another socket (${client.connectionId.toHexString()}) joined our presence (presenceId=${myPresenceId}).`);
    };

    db.presence_client.onInsert(clientHandler);

    this.duplicateWatcherCleanup = () => {
      try {
        db.presence_state.removeOnInsert(handler);
      } catch {
        /* best effort */
      }
      try {
        db.presence_state.removeOnUpdate(updateHandler);
      } catch {
        /* best effort */
      }
      try {
        db.presence_client.removeOnInsert(clientHandler);
      } catch {
        /* best effort */
      }
    };

    this.logger.info(`Duplicate instance watcher active for "${myName}" (presenceId=${myPresenceId})`);
  }

  /**
   * The name our presence row is registered under — `displayName` when set, else
   * `serviceName`. Duplicate detection compares against `presence_state.display_name`,
   * so it MUST read the same field `joinMultiplayerSession` writes: comparing against
   * `serviceName` alone silently disabled detection for every consumer that sets a
   * `displayName`.
   */
  private get presenceName(): string {
    return this.config.displayName ?? this.config.serviceName;
  }

  /**
   * Open the project's telemetry database only when the org's
   * `module_deployment` lists it Active for this project. A project has its Core
   * database at first, and a connect that names a database that does not exist
   * fails the whole start. When the list is not in the cache (an org subscription
   * without that table), the configured name is opened. The agents are
   * built with the name opened here, empty when none, so the connections they open
   * themselves (per-user pools, history reads) leave telemetry out too.
   *
   * Decided once per start: a telemetry database deployed later opens at the
   * agent's next start.
   */
  private async openDeployedTelemetry(manager: ConnectionManager, connections: SpacetimeConnections): Promise<void> {
    const { core, telemetry } = this.config.modules;
    let name = telemetry;
    if (manager.isTableCached('org', 'module_deployment')) {
      const projectId = projectIdOfDatabase(connections, core);
      name = (projectId && deployedOptionalModules(connections, projectId).telemetry) || '';
    }
    this.config = { ...this.config, modules: { ...this.config.modules, telemetry: name } };
    if (name) return manager.switchModules({ telemetry: name });
    this.logger.info(`${core}: the project has no telemetry database deployed; the agents run without telemetry`);
    this.telemetryValues = null;
  }

  private async joinMultiplayerSession(): Promise<bigint | null> {
    if (!this.connections) return null;

    if (!this.config.projectId) {
      this.logger.warn('No projectId configured — skipping multiplayer join. Set agent.projectId in your config file.');
      return null;
    }

    return joinMultiplayer(this.connections, {
      displayName: this.presenceName,
      avatarColor: this.config.avatarColor ?? '#6366F1',
      agentType: this.config.agentType ?? 'agent',
      projectId: this.config.projectId,
      // stop() keeps the heartbeat through the drain. A swept instance that re-registered
      // then would look like a new socket to its replacement, and that one would yield too.
      canReregister: () => !this.isShuttingDown,
    });
  }

  /** What /health reports for this runner; a host that runs several combines them. */
  getHealthStatus(): HealthStatus {
    const presenceId = this.connections ? getAgentPresenceId(this.connections) : null;
    // A module that gave up permanently (schema drift — see the ConnectionManager
    // onDisconnect guard) leaves the process ALIVE and idle, which no liveness
    // probe catches on its own.
    //
    // `status: 'unhealthy'` is load-bearing, not just a label: HealthServer's
    // defaultHealthCode turns it into a 503, so the probe FAILS and the
    // orchestrator restarts the container. That is deliberate. A restart cannot
    // fix stale bindings by itself, but it re-arms the crash-loop rescue, which
    // only fires for a container that actually fails — and re-pulling a corrected
    // image is the one real cure. Silently idling forever is the worse outcome:
    // it looks healthy and produces nothing.
    //
    // Same for an org connection that stays down: heartbeat and service
    // registration ride on it, so the platform already shows this service offline.
    const fatal = this._connectionManager?.hasFatalError() ?? false;
    const orgDown = (this._connectionManager?.downForMs('org') ?? 0) >= ORG_DOWN_UNHEALTHY_MS;
    return {
      status: fatal || orgDown ? 'unhealthy' : this.initialized ? 'healthy' : 'starting',
      timestamp: new Date().toISOString(),
      service: {
        name: this.config.serviceName,
        presenceId: presenceId?.toString() ?? null,
        projectId: this.config.projectId,
        online: presenceId !== null,
      },
      // Report every managed module (builtin + optional + external) generically.
      connections: this._connectionManager
        ? Object.fromEntries(
            Object.entries(this._connectionManager.getStatus()).map(
              ([name, s]) =>
                [name, s.fatalError ? `failed: ${s.fatalError}` : s.isConnected ? 'connected' : 'disconnected'] as const,
            ),
          )
        : {},
      agents: this.agents.map((a) => a.getStatus()),
    };
  }
}
