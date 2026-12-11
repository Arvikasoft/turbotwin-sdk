/**
 * Regression tests for empty-but-present env vars in config resolution.
 *
 * A service can declare `OPENAI_MODEL` with no value. `??` only falls through on
 * null/undefined, so the empty string would be treated as a real model name,
 * beat every downstream default (all of which are also `??`-guarded), and reach
 * OpenAI as `model: ''`: every chat turn would die with
 * `400 The requested model '' does not exist`.
 *
 * A key that is unset and a key set to "" must mean the same thing here.
 */
import { describe, it, expect, beforeEach, afterEach } from 'vite-plus/test';
import { configToRunnerConfig, type TurboTwinAgentConfig } from '../config-file.js';

const BASE = {
  version: 2,
  org: 'test-org',
  service: { name: 'svc', token: 'tok', id: 1 },
  connection: { uri: 'wss://example', projects: ['proj'], modules: {} },
  agent: { displayName: 'Test Agent' },
} as unknown as TurboTwinAgentConfig;

const SAVED: Record<string, string | undefined> = {};
const KEYS = [
  'OPENAI_MODEL',
  'OPENAI_IMPORT_MAPPING_MODEL',
  'OPENAI_API_KEY',
  'TT_LLM_KEY_SOURCE',
  'TTS_ENABLED',
  'AGENT_HEALTH_PORT',
];

beforeEach(() => {
  for (const k of KEYS) {
    SAVED[k] = process.env[k];
    delete process.env[k];
  }
});
afterEach(() => {
  for (const k of KEYS) {
    if (SAVED[k] === undefined) delete process.env[k];
    else process.env[k] = SAVED[k];
  }
});

describe('empty env vars resolve to undefined, not ""', () => {
  it('THE BUG: an empty OPENAI_MODEL must not become the model name', () => {
    process.env.OPENAI_MODEL = '';
    expect(configToRunnerConfig(BASE).openaiModel).toBeUndefined();
  });

  it('whitespace-only is also treated as unset', () => {
    process.env.OPENAI_MODEL = '   ';
    expect(configToRunnerConfig(BASE).openaiModel).toBeUndefined();
  });

  it('a real env value still wins', () => {
    process.env.OPENAI_MODEL = 'gpt-5.6-luna';
    expect(configToRunnerConfig(BASE).openaiModel).toBe('gpt-5.6-luna');
  });

  it('a real env value is trimmed', () => {
    process.env.OPENAI_MODEL = '  gpt-5.6-luna  ';
    expect(configToRunnerConfig(BASE).openaiModel).toBe('gpt-5.6-luna');
  });

  it('an unset OPENAI_MODEL stays undefined (unchanged behaviour)', () => {
    expect(configToRunnerConfig(BASE).openaiModel).toBeUndefined();
  });

  it('an explicit override still beats the env', () => {
    process.env.OPENAI_MODEL = 'from-env';
    expect(configToRunnerConfig(BASE, { openaiModel: 'from-override' }).openaiModel).toBe('from-override');
  });

  it('config-file model beats an EMPTY env rather than losing to it', () => {
    process.env.OPENAI_MODEL = '';
    const cfg = { ...BASE, openai: { apiKey: 'sk-x', model: 'from-config' } } as TurboTwinAgentConfig;
    expect(configToRunnerConfig(cfg).openaiModel).toBe('from-config');
  });

  it('the same guard covers importMappingModel', () => {
    // Identical `??` shape sits right beside the model line — same trap.
    process.env.OPENAI_IMPORT_MAPPING_MODEL = '';
    expect(configToRunnerConfig(BASE).importMappingModel).toBeUndefined();
  });
});

describe('an explicit env replaces process.env', () => {
  it('env = {}: no key, no byok, no TTS, the port from the config default only', () => {
    Object.assign(process.env, {
      OPENAI_API_KEY: 'sk-process',
      TT_LLM_KEY_SOURCE: 'byok',
      TTS_ENABLED: 'true',
      AGENT_HEALTH_PORT: '4999',
      OPENAI_MODEL: 'process-model',
    });
    const cfg = configToRunnerConfig(BASE, {}, {});
    expect(cfg.openaiApiKey).toBe('');
    expect(cfg.llmKeySource).toBeUndefined();
    expect(cfg.tts).toBeUndefined();
    expect(cfg.healthPort).toBe(3000);
    expect(cfg.openaiModel).toBeUndefined();
  });
});
