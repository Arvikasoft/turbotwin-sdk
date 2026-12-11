/**
 * Config File — Schema and loader for turbotwin-agent.json
 *
 * Single V2 schema used everywhere:
 * - Config file (turbotwin-agent.json)
 * - SERVICE_CONFIG_JSON env var (platform-injected, same format)
 * - Programmatic overrides
 *
 * The agent-agnostic half (version/org/service/connection/health/logLevel, the
 * legacy normalizer, and module-name derivation) lives in `@turbotwin/sdk/service`
 * so non-agent containers share it. This file adds only the agent-shaped fields:
 * `agent`, `openai`, `tts`.
 */

import { z } from 'zod';
import { readFileSync } from 'fs';
import {
  ServiceConfigSchema,
  normalizeServiceConfig,
  readServiceConfigJson,
  deriveModuleNames,
} from '@turbotwin/sdk/service';
import type { AgentRunnerConfig, AgentRunnerConfigOverrides } from './agent-runner.js';
import { DEFAULT_TTS_MODEL, TTS_MODELS, TTS_VOICES, defaultTtsVoice } from './tts-openai.js';

type TtsRunnerConfig = NonNullable<AgentRunnerConfig['tts']>;

// ---------------------------------------------------------------------------
// V2 Schema (the only config format) — the service schema + agent fields
// ---------------------------------------------------------------------------

const ConfigSchema = ServiceConfigSchema.extend({
  agent: z.object({
    displayName: z.string(),
    avatarColor: z.string().optional(),
    agentType: z.string().optional(),
  }),
  openai: z
    .object({
      importMappingModel: z.string().optional(),
      apiKey: z.string(),
      model: z.string().optional(),
    })
    .optional(),
  tts: z
    .object({
      enabled: z.boolean().optional(),
      apiKey: z.string().optional(),
      model: z.enum(TTS_MODELS).optional(),
      voice: z.enum(TTS_VOICES).optional(),
    })
    .optional(),
});

export type TurboTwinAgentConfig = z.infer<typeof ConfigSchema>;

// ---------------------------------------------------------------------------
// Loading (normalizer + module derivation are shared via @turbotwin/sdk/service)
// ---------------------------------------------------------------------------

/**
 * Load and validate a turbotwin-agent.json config file.
 * Normalizes legacy formats (V1, flat SERVICE_CONFIG_JSON) to V2 automatically.
 */
export function loadConfigFile(path: string): TurboTwinAgentConfig {
  const json = JSON.parse(readFileSync(path, 'utf-8'));
  return ConfigSchema.parse(normalizeServiceConfig(json));
}

/**
 * Try to load config from a file, falling back to SERVICE_CONFIG_JSON env var
 * (injected by the platform during container deployment).
 * Returns null if neither source is available.
 */
export function loadConfigFileOrEnv(path: string): TurboTwinAgentConfig | null {
  const json = readServiceConfigJson(path);
  if (!json) return null;
  return ConfigSchema.parse(normalizeServiceConfig(json));
}

/**
 * An env var that exists but is empty (or whitespace) means UNSET, not "".
 *
 * Service platforms render a declared-but-unset key as `KEY=`, and `??` treats
 * that empty string as a real value — so it wins over every downstream default,
 * which is also `??`-guarded. For a model name that reaches the provider as
 * `model: ''` and 400s every call.
 */
function blank(v: string | undefined): string | undefined {
  const trimmed = v?.trim();
  return trimmed ? trimmed : undefined;
}

function resolveTtsConfig(
  cfg: TurboTwinAgentConfig,
  overrides: AgentRunnerConfigOverrides | undefined,
  env: NodeJS.ProcessEnv,
): TtsRunnerConfig | undefined {
  const openaiKey = overrides?.openaiApiKey ?? cfg.openai?.apiKey ?? env.OPENAI_API_KEY ?? '';
  const ttsApiKey = overrides?.tts?.apiKey ?? cfg.tts?.apiKey ?? openaiKey;
  const enabled = overrides?.tts?.enabled ?? cfg.tts?.enabled ?? env.TTS_ENABLED === 'true';

  if (!enabled || !ttsApiKey) return undefined;

  // A voice the model lacks loads: AgentTts speaks the model's default voice instead (ttsVoiceForModel).
  // No voice set: the model's own default, so a config that pins only tts-1 keeps nova.
  const model = overrides?.tts?.model ?? cfg.tts?.model ?? DEFAULT_TTS_MODEL;
  return {
    enabled: true,
    apiKey: ttsApiKey,
    model,
    voice: overrides?.tts?.voice ?? cfg.tts?.voice ?? defaultTtsVoice(model),
  };
}

// ---------------------------------------------------------------------------
// Conversion to AgentRunnerConfig
// ---------------------------------------------------------------------------

/**
 * Convert a V2 config to AgentRunnerConfig, with optional overrides.
 */
export function configToRunnerConfig(
  cfg: TurboTwinAgentConfig,
  overrides?: AgentRunnerConfigOverrides,
  env: NodeJS.ProcessEnv = process.env,
): AgentRunnerConfig {
  const project = cfg.connection.projects[0];
  if (cfg.connection.projects.length > 1) {
    console.warn(
      `[config] Multiple projects specified — using first project "${project}". ` +
        `Multi-project agents are not yet supported.`,
    );
  }

  const modules = deriveModuleNames(cfg.org, project, cfg.connection.modules);

  return {
    stdbUri: overrides?.stdbUri ?? cfg.connection.uri,
    stdbToken: overrides?.stdbToken ?? cfg.service.token,
    modules: {
      core: overrides?.modules?.core ?? modules.core,
      telemetry: overrides?.modules?.telemetry ?? modules.telemetry,
      memory: overrides?.modules?.memory ?? modules.memory,
      multiplayer: overrides?.modules?.multiplayer ?? modules.multiplayer,
      org: overrides?.modules?.org ?? modules.org,
    },
    moduleTables: overrides?.moduleTables ?? cfg.connection.moduleTables,
    // serviceName: stable identity (dup-watcher key, health reporting) — sourced
    // from service.name. displayName: branded user-facing label — sourced from
    // agent.displayName. They've collapsed historically; this keeps them
    // independent so per-customer branded display names don't break dup-detection.
    serviceName: overrides?.serviceName ?? cfg.service.name,
    displayName: overrides?.displayName ?? cfg.agent.displayName,
    serviceId: overrides?.serviceId ?? cfg.service.id,
    avatarColor: overrides?.avatarColor ?? cfg.agent.avatarColor,
    agentType: overrides?.agentType ?? cfg.agent.agentType,
    projectId: overrides?.projectId ?? `${cfg.org}-${project}`,
    project: overrides?.project ?? project,
    org: overrides?.org ?? cfg.org,
    openaiApiKey: overrides?.openaiApiKey ?? cfg.openai?.apiKey ?? env.OPENAI_API_KEY ?? '',
    // `blank()` not a bare `??`: an env var that EXISTS but is empty
    // ("OPENAI_MODEL=" in a service config, which platforms render for any
    // declared-but-unset key) is not a model name, yet `??` passes it straight
    // through — and every downstream default is also `??`-guarded, so the empty
    // string survives all the way to the API as `model: ''` and every call 400s
    // with "The requested model '' does not exist". An unset key and a key
    // set to "" must mean the same thing.
    openaiModel: overrides?.openaiModel ?? cfg.openai?.model ?? blank(env.OPENAI_MODEL),
    // Bring-your-own key: the org module's deploy path injects this env var
    // when the org's own OPENAI_API_KEY is recorded as org-supplied.
    llmKeySource: overrides?.llmKeySource ?? (env.TT_LLM_KEY_SOURCE === 'byok' ? 'byok' : undefined),
    importMappingModel:
      overrides?.importMappingModel ?? cfg.openai?.importMappingModel ?? blank(env.OPENAI_IMPORT_MAPPING_MODEL),
    tts: resolveTtsConfig(cfg, overrides, env),
    healthPort: overrides?.healthPort ?? cfg.health?.port ?? parseInt(env.AGENT_HEALTH_PORT ?? '3000', 10),
    logLevel: overrides?.logLevel ?? cfg.logLevel ?? env.AGENT_LOG_LEVEL ?? 'info',
  };
}

// ---------------------------------------------------------------------------
// Backwards-compatible exports (deprecated)
// ---------------------------------------------------------------------------

/** @deprecated Use configToRunnerConfig instead */
export const configFileToRunnerConfig = configToRunnerConfig;

/** @deprecated SERVICE_CONFIG_JSON is now auto-normalized to V2 */
export function serviceConfigToRunnerConfig(
  cfg: unknown,
  overrides?: AgentRunnerConfigOverrides,
  env: NodeJS.ProcessEnv = process.env,
): AgentRunnerConfig {
  const normalized = normalizeServiceConfig(cfg as Record<string, unknown>);
  return configToRunnerConfig(ConfigSchema.parse(normalized), overrides, env);
}
