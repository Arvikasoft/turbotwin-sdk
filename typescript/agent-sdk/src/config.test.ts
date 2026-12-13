import { afterEach, describe, expect, it, vi } from 'vitest';
import { type AgentConfig, loadConfig } from './config.js';

describe('loadConfig', () => {
  afterEach(() => vi.unstubAllEnvs());

  it('has no default host: throws when STDB_URI and stdbUri are unset', () => {
    vi.stubEnv('STDB_URI', '');
    expect(() => loadConfig()).toThrow(/STDB_URI/);
  });

  it('accepts a Core-only agent without a telemetry field', () => {
    vi.stubEnv('STDB_TELEMETRY_MODULE', undefined);
    const config: AgentConfig = { stdbUri: 'ws://localhost', stdbCoreModule: 'test-core', stdbToken: 'test' };
    expect(loadConfig(config).stdbTelemetryModule).toBe('');
  });

  it('takes the URI from the override, else STDB_URI', () => {
    vi.stubEnv('STDB_URI', 'wss://env.example');
    expect(loadConfig().stdbUri).toBe('wss://env.example');
    expect(loadConfig({ stdbUri: 'wss://override.example' }).stdbUri).toBe('wss://override.example');
  });
});
