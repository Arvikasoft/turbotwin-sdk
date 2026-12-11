/**
 * A config file's `tts.model` must accept every model the runtime accepts.
 *
 * `TtsModel` was widened to three OpenAI speech models while the zod schema
 * behind turbotwin-agent.json and SERVICE_CONFIG_JSON still listed `tts-1`
 * only, so a config naming `tts-1-hd` or `gpt-4o-mini-tts` threw a ZodError at
 * load. Both now read one list: a model added there loads, and a model removed
 * there fails at load instead of going silent at runtime.
 */
import { describe, it, expect, afterAll } from 'vite-plus/test';
import { mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { loadConfigFile, loadConfigFileOrEnv, configToRunnerConfig } from '../config-file.js';
import { DEFAULT_TTS_MODEL, TTS_MODELS, TTS_VOICES, defaultTtsVoice } from '../tts-openai.js';

const dir = mkdtempSync(join(tmpdir(), 'tts-model-'));
afterAll(() => rmSync(dir, { recursive: true, force: true }));

function configJson(tts: Record<string, unknown>): string {
  return JSON.stringify({
    version: 2,
    org: 'test-org',
    service: { name: 'svc', token: 'tok', id: 1 },
    connection: { uri: 'wss://example', projects: ['proj'], modules: {} },
    agent: { displayName: 'Test Agent' },
    tts: { enabled: true, apiKey: 'sk-test', ...tts },
  });
}

let files = 0;
function write(tts: Record<string, unknown>): string {
  const path = join(dir, `agent-${files++}.json`);
  writeFileSync(path, configJson(tts));
  return path;
}

describe('config file tts.model and tts.voice follow the runtime lists', () => {
  it.each(['tts-1', 'tts-1-hd', 'gpt-4o-mini-tts'])('loads tts.model %s', (model) => {
    expect(configToRunnerConfig(loadConfigFile(write({ model }))).tts?.model).toBe(model);
  });

  it('accepts every TTS_MODELS entry', () => {
    for (const model of TTS_MODELS) {
      expect(loadConfigFile(write({ model })).tts?.model).toBe(model);
    }
  });

  it('refuses a model outside the list at load', () => {
    expect(() => loadConfigFile(write({ model: 'not-a-tts-model' }))).toThrow(/invalid_value/);
  });

  it('SERVICE_CONFIG_JSON (the platform path) takes the same list', () => {
    const saved = process.env.SERVICE_CONFIG_JSON;
    process.env.SERVICE_CONFIG_JSON = configJson({ model: 'gpt-4o-mini-tts' });
    try {
      expect(loadConfigFileOrEnv(join(dir, 'missing.json'))?.tts?.model).toBe('gpt-4o-mini-tts');
    } finally {
      if (saved === undefined) delete process.env.SERVICE_CONFIG_JSON;
      else process.env.SERVICE_CONFIG_JSON = saved;
    }
  });

  it('defaults to gpt-realtime-2.1-mini / coral', () => {
    expect(configToRunnerConfig(loadConfigFile(write({}))).tts).toMatchObject({
      model: 'gpt-realtime-2.1-mini',
      voice: 'coral',
    });
  });

  it("a config that pins only the model gets that model's default voice", () => {
    expect(configToRunnerConfig(loadConfigFile(write({ model: 'tts-1' }))).tts).toMatchObject({
      model: 'tts-1',
      voice: 'nova',
    });
  });

  it('configOverrides may set tts without model and voice; the SDK default fills both', () => {
    const tts = configToRunnerConfig(loadConfigFile(write({})), { tts: { enabled: true, apiKey: 'sk-test' } }).tts;
    expect(tts).toMatchObject({ model: DEFAULT_TTS_MODEL, voice: defaultTtsVoice(DEFAULT_TTS_MODEL) });
  });

  it('a gpt-realtime model loads with a Realtime voice', () => {
    const tts = configToRunnerConfig(loadConfigFile(write({ model: 'gpt-realtime-2.1-mini', voice: 'marin' }))).tts;
    expect(tts).toMatchObject({ model: 'gpt-realtime-2.1-mini', voice: 'marin' });
  });

  // A voice the model lacks loads from every path; AgentTts then speaks the model's default voice
  // (tts-voice-for-model.test.ts). configOverrides is code that zod never parsed (an agent casts env TTS_VOICE into it).
  const overrides = (model: string, voice: string) => ({ tts: { enabled: true, apiKey: 'sk-test', model, voice } }) as never;

  it.each([
    ['tts-1', 'marin'],
    ['tts-1-hd', 'cedar'],
    ['gpt-realtime-2.1-mini', 'nova'],
    ['gpt-realtime-2.1-mini', 'fable'],
  ])('%s + %s (a voice the model lacks) loads from the file and from configOverrides', (model, voice) => {
    expect(configToRunnerConfig(loadConfigFile(write({ model, voice }))).tts).toMatchObject({ model, voice });
    expect(configToRunnerConfig(loadConfigFile(write({})), overrides(model, voice)).tts).toMatchObject({ model, voice });
  });

  it('tts.voice accepts every TTS_VOICES entry and nothing else', () => {
    for (const voice of TTS_VOICES) {
      expect(loadConfigFile(write({ voice })).tts?.voice).toBe(voice);
    }
    expect(() => loadConfigFile(write({ voice: 'bogus' }))).toThrow(/invalid_value/);
  });
});
