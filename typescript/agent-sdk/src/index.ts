// Core
export {
  BaseAgent,
  getCurrentAgentContext,
  runInAgentContext,
  formatAskerLiveContext,
  type AgentStatus,
  type BaseAgentConfig,
  type LLMConfig,
  type AgentCallContext,
  type AskerFocus,
} from './base-agent.js';
export { isUnfinishedReply } from './chat-subscription.js';
export { SentenceBuffer, splitIntoSentences } from './sentence-buffer.js';
export {
  type TtsConfig,
  type TtsModel,
  type TtsVoice,
  assertTtsVoiceForModel,
  DEFAULT_TTS_MODEL,
  defaultTtsVoice,
  makeTtsCacheKey,
  normalizeTtsText,
  synthesizeOpenAiPcm,
  TTS_MODELS,
  REALTIME_TTS_VOICES,
  TTS_PCM_MIME,
  TTS_SAMPLE_RATE,
  TTS_VOICES,
} from './tts-openai.js';
export { AgentTts, type SpeakMessageParams, type TtsMessageRef, type TtsPrewarmSummary } from './agent-tts.js';
export { Logger, type LogLevel } from './logger.js';
export { WorkingMemory } from './working-memory.js';
export { type AgentConfig, loadConfig } from './config.js';

// Multiplayer
export {
  joinMultiplayer,
  leaveMultiplayer,
  getAgentPresenceId,
  getDefaultSessionId,
  getOnlinePlayers,
  type JoinMultiplayerOptions,
} from './multiplayer.js';

// User token relay
export {
  UserTokenManager,
  getUserTokenManager,
  disposeUserTokenManager,
  getCallerToken,
  type IdentityLike,
} from './user-tokens.js';

// Agent → Claude Code handoff
export {
  createHandoffBundle,
  type CreateHandoffBundleArgs,
  type CreateHandoffBundleResult,
  type HandoffConnectionLike,
} from './handoff.js';

// Project plane (per-user WS pool + caller→project resolver)
export { ProjectConnectionPool, type ProjectModules, type ProjectPoolOptions, type ManagerLike } from './project-pool.js';
export {
  createProjectResolver,
  createProjectResolverWithReason,
  createCallerTemporalConfigResolver,
  currentRouteForUser,
  PROJECT_TOKEN_AUDIENCE,
  type ProjectResolverDeps,
  type CallerProject,
  type CallerTemporalDeps,
} from './project-resolver.js';
export { projectIdFromRoute, projectNameFromOrg } from './project-names.js';
// Caller reads: one-off queries over the asker's connection, per tool call
export {
  readSnapshot,
  readTwin,
  readDisplayNames,
  isPackedValue,
  readPropertyValues,
  readWithNames,
  viewOf,
  sqlLit,
  type ReadPlan,
  type Snapshot,
} from '@turbotwin/sdk';
export {
  PendingActionStore,
  CONFIRM_REQUIRED_REDUCERS,
  CONFIRM_PROMPT_RE,
  CONFIRM_DECISION_RE,
  blockedWithConfirmCarveOut,
  type PendingAction,
} from './confirm-actions.js';

// Tool factories
export {
  createTwinTools,
  CALLER_READ_REFUSAL,
  callerReadRefusal,
  createMultiplayerTools,
  createSessionTools,
  createMemoryTool,
  createTemporalTools,
  createReducerRegistryTools,
  createTableRegistryTools,
  countOverHttp,
  type RowCounter,
  createConnectionTools,
  createChatHistoryTools,
  createTurbotUiTools,
  createRenderTools,
  createSnapTools,
  SNAP_TOOL_DESCRIPTIONS,
  createHandoffTools,
  createMcpTools,
  withInjectedArgs,
  awaitReducer,
  routeReducer,
  withEditProvenance,
  DEFAULT_CALLER_SCOPED_MODULES,
  type CallerConnectionResolver,
  type TwinToolsOptions,
  type ReducerRegistryToolsOptions,
  type HandoffToolsOptions,
  type McpServerSpec,
  type McpHealth,
  type McpToolHandle,
  type MultiplayerToolsOptions,
  type TemporalToolsOptions,
  type ConnectionToolsOptions,
} from './tools/index.js';

// Markdown skills and docs behind one read_skill tool
export {
  createSkillTools,
  docsPageUrl,
  loadSkills,
  parseFrontmatter,
  SKILL_PAGE_LIMIT,
  type DocsSite,
  type SkillEntry,
} from './skills.js';

// Log Capture
// Log capture now lives in @turbotwin/sdk/service (shared with non-agent containers).
// Re-exported here so existing agent imports keep working.
export {
  initLogCapture,
  stopLogCapture,
  getLogSnapshot,
  getLogDelta,
  getLogLines,
  type LogLine,
} from '@turbotwin/sdk/service';

// AgentRunner
export {
  AgentRunner,
  type AgentRunnerConfig,
  type AgentRunnerConfigOverrides,
  type AgentFactory,
  type AgentRunnerOptions,
} from './agent-runner.js';
export { HealthServer, type HealthStatus } from './health-server.js';
// The dependency-free container runtime (heartbeat + log shipping). Non-agent
// containers import this straight from `@turbotwin/sdk/service` — no LangChain needed.
export { ServiceRuntime, type ServiceRuntimeOptions } from '@turbotwin/sdk/service';
export {
  loadConfigFile,
  loadConfigFileOrEnv,
  configToRunnerConfig,
  configFileToRunnerConfig,
  serviceConfigToRunnerConfig,
  type TurboTwinAgentConfig,
} from './config-file.js';

// Re-export SDK essentials
export { ConnectionManager, type SpacetimeConnections, type SdkConfig } from '@turbotwin/sdk';

export { ResponsesChatModel, type ReasoningEffort, type ResponsesChatModelParams } from './responses-model.js';
