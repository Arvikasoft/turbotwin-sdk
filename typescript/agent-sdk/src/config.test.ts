import { afterEach, describe, expect, it, vi } from 'vitest';
import { loadConfig } from './config.js';

describe('loadConfig', () => {
  afterEach(() => vi.unstubAllEnvs());

  it('has no default host: throws when STDB_URI and stdbUri are unset', () => {
    vi.stubEnv('STDB_URI', '');
    expect(() => loadConfig()).toThrow(/STDB_URI/);
  });

  it('takes the URI from the override, else STDB_URI', () => {
    vi.stubEnv('STDB_URI', 'wss://env.example');
    expect(loadConfig().stdbUri).toBe('wss://env.example');
    expect(loadConfig({ stdbUri: 'wss://override.example' }).stdbUri).toBe('wss://override.example');
  });
});
