/**
 * Agent configuration types and loader
 */

export interface AgentConfig {
  /** Spacetime WebSocket URI */
  stdbUri: string;
  /** Authentication token */
  stdbToken: string;
  /** Core module database name */
  stdbCoreModule: string;
  /** Telemetry module database name; '' skips it (a project has Telemetry only once an org admin deploys it) */
  stdbTelemetryModule?: string;
  /** Memory module database name */
  stdbMemoryModule?: string;
  /** Multiplayer module database name */
  stdbMultiplayerModule?: string;
  /** Project ID */
  stdbProjectId?: string;
}

/**
 * Load agent configuration from environment variables.
 * Falls back to sensible defaults for optional fields.
 *
 * `stdbUri` (or `STDB_URI`) is required: your instance's WebSocket URL,
 * e.g. `wss://<your-instance>`. There is no default host; it throws when unset.
 */
export function loadConfig(overrides?: Partial<AgentConfig>): AgentConfig {
  const stdbUri = overrides?.stdbUri ?? process.env.STDB_URI;
  if (!stdbUri)
    throw new Error('loadConfig: set STDB_URI (or pass stdbUri) to your instance URL, e.g. wss://<your-instance>');
  return {
    stdbUri,
    stdbToken: overrides?.stdbToken ?? process.env.STDB_TOKEN ?? '',
    stdbCoreModule: overrides?.stdbCoreModule ?? process.env.STDB_CORE_MODULE ?? '',
    stdbTelemetryModule: overrides?.stdbTelemetryModule ?? process.env.STDB_TELEMETRY_MODULE ?? '',
    stdbMemoryModule: overrides?.stdbMemoryModule ?? process.env.STDB_MEMORY_MODULE,
    stdbMultiplayerModule: overrides?.stdbMultiplayerModule ?? process.env.STDB_MULTIPLAYER_MODULE,
    stdbProjectId: overrides?.stdbProjectId ?? process.env.STDB_PROJECT_ID,
  };
}
