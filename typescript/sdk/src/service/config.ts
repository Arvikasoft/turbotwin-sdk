/**
 * Service Config — the platform's container contract.
 *
 * The platform injects `SERVICE_CONFIG_JSON` into every deployed container: the
 * provisioned service token, the WebSocket URI, and the module→database map built
 * from the service's `target_modules`. The same shape can be written to a config
 * file for local runs.
 *
 * This is the AGENT-AGNOSTIC half: any container (simulator, connector, worker)
 * needs it. The agent SDK layers `agent`/`openai`/`tts` on top via `.extend()`;
 * the schema below is `.passthrough()` so those fields survive parsing here.
 */

import { z } from 'zod';
import { readFileSync, existsSync } from 'fs';
import type { SdkConfig } from '../connection.js';
import { orgModuleNames, projectModuleNames } from '../naming.js';

export const ServiceConfigSchema = z
  .object({
    version: z.literal(2),
    org: z.string(),
    service: z.object({
      name: z.string(),
      token: z.string(),
      id: z.number().optional(),
    }),
    connection: z.object({
      uri: z.string(),
      projects: z.array(z.string()).min(1),
      /** Db-name overrides, keyed by module name (builtin or external). */
      modules: z.record(z.string(), z.string()).optional(),
      /**
       * Subscription table-list overrides, keyed by module name. Omit a module to
       * subscribe to every generated table (the default).
       *
       * Config-file reachable on purpose: a subscribe batch fails WHOLE, so when a
       * module's bindings run ahead of its deployed schema the client is blinded to
       * every table in that module and the retry loops on the same bad list. Being
       * able to narrow the list in config means a deployed agent can be unblocked
       * without a rebuild while the module gets republished.
       */
      moduleTables: z.record(z.string(), z.array(z.string())).optional(),
    }),
    health: z.object({ port: z.number().optional() }).optional(),
    logLevel: z.string().optional(),
  })
  .passthrough();

export type ServiceConfig = z.infer<typeof ServiceConfigSchema>;

/** Parse the project name out of a "{org}-{project}-core" db name, else `fallback`. */
function projectFromCoreDb(org: string, coreDb: string, fallback = 'default'): string {
  const prefix = `${org}-`;
  const suffix = '-core';
  if (coreDb.startsWith(prefix) && coreDb.endsWith(suffix)) return coreDb.slice(prefix.length, -suffix.length);
  return fallback;
}

/**
 * Normalize legacy config formats to the current V2 schema.
 *
 * Handles:
 * - Old flat SERVICE_CONFIG_JSON (connection_uri, org_name, target_modules)
 * - V1 configs (version: 1, explicit module names)
 */
export function normalizeServiceConfig(json: Record<string, unknown>): Record<string, unknown> {
  // Already V2 nested format — return as-is
  if (json.version === 2 && json.connection && typeof json.connection === 'object') {
    return json;
  }

  // Flat SERVICE_CONFIG_JSON format (version: 2, connection_uri, org_name, target_modules)
  if (json.version === 2 && typeof json.connection_uri === 'string') {
    const orgName = json.org_name as string;
    const targetModules = json.target_modules as Record<string, string> | undefined;
    const coreDb = targetModules?.['Core'] ?? '';
    const project = projectFromCoreDb(orgName, coreDb);

    return {
      version: 2,
      org: orgName,
      service: {
        name: json.service_name ?? json.service_id?.toString() ?? 'Agent',
        token: json.token,
        id: json.service_id,
      },
      connection: {
        uri: json.connection_uri,
        projects: [project],
        modules: targetModules
          ? {
              core: targetModules['Core'],
              telemetry: targetModules['Telemetry'],
              memory: targetModules['AgentMemory'],
              multiplayer: targetModules['Multiplayer'],
              ...(targetModules['Org'] ? { org: targetModules['Org'] } : {}),
            }
          : undefined,
      },
      agent: {
        displayName: json.service_name ?? 'Agent',
        agentType: (json as Record<string, unknown>).service_type
          ? String((json as Record<string, unknown>).service_type).toLowerCase()
          : 'agent',
      },
    };
  }

  // V1 format (version: 1, explicit module names)
  if (json.version === 1) {
    const conn = json.connection as Record<string, unknown>;
    const modules = conn?.modules as Record<string, string> | undefined;
    const agent = json.agent as Record<string, unknown>;
    const service = json.service as Record<string, unknown>;
    const org = json.org as string;

    // Derive project from core module name or agent.projectId
    const coreDb = modules?.core ?? '';
    const project = projectFromCoreDb(org, coreDb, (agent?.projectId as string) ?? 'default');

    return {
      version: 2,
      org,
      service: {
        name: service?.name,
        token: service?.token,
        id: service?.id,
      },
      connection: {
        uri: conn?.uri,
        projects: [project],
        modules: modules
          ? {
              core: modules.core,
              telemetry: modules.telemetry,
              memory: modules.memory,
              multiplayer: modules.multiplayer,
            }
          : undefined,
      },
      agent: {
        displayName: agent?.displayName ?? service?.name,
        avatarColor: agent?.avatarColor,
        agentType: agent?.agentType,
      },
      openai: json.openai,
      health: json.health,
      logLevel: json.logLevel,
    };
  }

  // Unknown format — return as-is, let zod validation produce the error
  return json;
}

/**
 * Read the raw config JSON: the file if it exists, else `SERVICE_CONFIG_JSON`
 * (injected by the platform on deploy). Returns null when neither exists.
 * Not normalized or validated — callers parse with their own schema.
 */
export function readServiceConfigJson(path = './turbotwin-agent.json'): Record<string, unknown> | null {
  if (existsSync(path)) {
    return JSON.parse(readFileSync(path, 'utf-8'));
  }
  const envJson = process.env.SERVICE_CONFIG_JSON;
  if (envJson) {
    return JSON.parse(envJson);
  }
  return null;
}

/**
 * Module database names for an org/project (see ../naming.ts), with per-module
 * overrides from the config. Never hardcode these — they differ per instance
 * and per org. It names every module whether the project has it or not: a new
 * project has only Core, so a database it lacks needs an empty override.
 */
export function deriveModuleNames(org: string, project: string, overrides?: Record<string, string>) {
  // Only set keys override (`??` semantics): legacy-config normalization passes
  // `{ memory: modules.memory }` even when the key is absent.
  const set = Object.fromEntries(Object.entries(overrides ?? {}).filter(([, v]) => v != null));
  return { ...orgModuleNames(org), ...projectModuleNames(org, project), ...set };
}

/** Load + normalize + validate the service config. Throws if no config source exists. */
export function loadServiceConfig(path = './turbotwin-agent.json'): ServiceConfig {
  const json = readServiceConfigJson(path);
  if (!json) {
    throw new Error(
      `Config not found: no file at '${path}' and no SERVICE_CONFIG_JSON env var.\n` +
        `Either provide a config file, or deploy through the platform (which injects ` +
        `SERVICE_CONFIG_JSON automatically).`,
    );
  }
  return ServiceConfigSchema.parse(normalizeServiceConfig(json));
}

export interface ResolvedServiceConfig {
  org: string;
  project: string;
  serviceName: string;
  serviceId?: number;
  healthPort: number;
  logLevel: string;
  sdkConfig: SdkConfig;
}

/**
 * Flatten a ServiceConfig into the values a container actually needs, including a
 * ready-to-use `SdkConfig` for `new ConnectionManager(...)`.
 *
 * NOTE the module names here are only db names — they do NOT subscribe you to
 * anything. ConnectionManager subscribes per-table from the bindings you inject,
 * and a module you only call reducers on (e.g. `{org}-org` for logs/heartbeat)
 * needs no subscription at all.
 */
export function resolveServiceConfig(cfg: ServiceConfig): ResolvedServiceConfig {
  const project = cfg.connection.projects[0];
  const modules = deriveModuleNames(cfg.org, project, cfg.connection.modules);

  return {
    org: cfg.org,
    project,
    serviceName: cfg.service.name,
    serviceId: cfg.service.id,
    healthPort: cfg.health?.port ?? Number(process.env.HEALTH_PORT ?? 3000),
    logLevel: cfg.logLevel ?? process.env.LOG_LEVEL ?? 'info',
    sdkConfig: {
      stdbUri: cfg.connection.uri,
      stdbToken: cfg.service.token,
      stdbCoreModule: modules.core,
      stdbTelemetryModule: modules.telemetry,
      stdbMemoryModule: modules.memory,
      stdbMultiplayerModule: modules.multiplayer,
      stdbOrgModule: modules.org,
    },
  };
}
