/**
 * A voice the model lacks never stops the agent. Every path (the config file, SERVICE_CONFIG_JSON,
 * configOverrides, a hand-built config, a direct `new AgentTts`) builds the agent; `AgentTts` logs an error and
 * speaks with the model's default voice. A wrong voice is a smaller failure than a dead agent: an env pin
 * `TTS_VOICE=nova` left over next to a Realtime model used to stop the agent's text replies too.
 *
 * Voice sets: OpenAI's text-to-speech guide (tts-1 and tts-1-hd take nine voices, gpt-4o-mini-tts all thirteen)
 * and the Realtime API's voice list.
 */
import { afterEach, describe, it, expect, vi } from 'vite-plus/test';
import { AgentTts } from '../agent-tts.js';
import { assertTtsVoiceForModel, type TtsModel, type TtsVoice } from '../tts-openai.js';

const build = (model: string, voice: string) =>
  new AgentTts(
    'test-agent',
    { enabled: true, apiKey: 'sk-test', model: model as TtsModel, voice: voice as TtsVoice },
    {} as never,
    (() => {}) as never,
    () => {},
  );
const voiceOf = (tts: AgentTts): string => (tts as unknown as { config: { voice: string } }).config.voice;

describe('AgentTts speaks a voice the model lacks with its default voice', () => {
  afterEach(() => vi.restoreAllMocks());

  it.each([
    ['gpt-realtime-2.1-mini', 'nova', 'coral'],
    ['gpt-realtime-2.1-mini', 'onyx', 'coral'],
    ['gpt-realtime-2.1-mini', 'fable', 'coral'],
    ['tts-1', 'marin', 'nova'],
    ['tts-1-hd', 'ballad', 'nova'],
    ['tts-1', 'verse', 'nova'],
    ['tts-1-hd', 'cedar', 'nova'],
  ])('%s + %s builds, logs an error and speaks %s', (model, voice, fallback) => {
    const error = vi.spyOn(console, 'error').mockImplementation(() => {});
    expect(voiceOf(build(model, voice))).toBe(fallback);
    expect(error).toHaveBeenCalledWith(expect.stringContaining(`TTS voice "${voice}" is not available on ${model}`));
  });

  it.each([
    ['tts-1', 'nova'],
    ['tts-1-hd', 'sage'],
    ['gpt-4o-mini-tts', 'marin'],
    ['gpt-4o-mini-tts', 'nova'],
    ['gpt-realtime-2.1-mini', 'marin'],
  ])('%s + %s keeps its voice', (model, voice) => {
    const error = vi.spyOn(console, 'error').mockImplementation(() => {});
    expect(voiceOf(build(model, voice))).toBe(voice);
    expect(error).not.toHaveBeenCalled();
  });

  it('a model outside TTS_MODELS (a cast past the type) builds and keeps its voice', () => {
    expect(voiceOf(build('gpt-realtime-not-listed', 'marin'))).toBe('marin');
  });

  it('assertTtsVoiceForModel is the hard check for a caller that wants one', () => {
    expect(() => assertTtsVoiceForModel('gpt-realtime-2.1-mini', 'nova')).toThrow(
      'TTS voice "nova" is not available on gpt-realtime-2.1-mini',
    );
    expect(() => assertTtsVoiceForModel('gpt-realtime-2.1-mini', 'coral')).not.toThrow();
  });
});
