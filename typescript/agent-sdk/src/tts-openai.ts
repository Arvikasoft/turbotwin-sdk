/**
 * OpenAI text-to-speech (PCM 24 kHz mono) and TTS cache key helpers.
 */

import { createHash } from 'node:crypto';
import type { RealtimeClientEvent, RealtimeResponseUsage, RealtimeServerEvent } from 'openai/resources/realtime/realtime';

export const TTS_PCM_MIME = 'audio/pcm;rate=24000;channels=1';
export const TTS_SAMPLE_RATE = 24_000;
export const TTS_PROVIDER = 'openai';

/**
 * OpenAI speech models the runtime accepts: the one list behind `TtsModel` and
 * the config file's `tts.model` enum, so the two cannot drift. OpenAI retires
 * the first three on 2027-01-06 and names `gpt-realtime-2.1-mini` (Realtime API
 * only, see `synthesizeRealtimePcm`) as their successor. Once a retired name is
 * removed here, a config that still names it fails at load instead of going
 * silent at runtime. The model name is part of the tts_cache key, so switching
 * is cache-safe (new keys, old rows simply stop being hit) but synthesizes
 * every clip again: run `prewarmTexts()` in the same rollout.
 */
export const TTS_MODELS = ['tts-1', 'tts-1-hd', 'gpt-4o-mini-tts', 'gpt-realtime-2.1-mini'] as const;
export type TtsModel = (typeof TTS_MODELS)[number];
/**
 * Voices the runtime accepts; also the config file's `tts.voice` enum. The
 * union of every model's voices: `TTS_VOICES_BY_MODEL` says which model takes which.
 */
export const TTS_VOICES = [
  'nova',
  'alloy',
  'echo',
  'fable',
  'onyx',
  'shimmer',
  'ash',
  'ballad',
  'coral',
  'sage',
  'verse',
  'marin',
  'cedar',
] as const;
export type TtsVoice = (typeof TTS_VOICES)[number];
/** The voices the Realtime API offers (no nova, fable or onyx). */
export const REALTIME_TTS_VOICES = [
  'alloy',
  'ash',
  'ballad',
  'coral',
  'echo',
  'sage',
  'shimmer',
  'verse',
  'marin',
  'cedar',
] as const satisfies readonly TtsVoice[];
/** The voices `tts-1` and `tts-1-hd` take (OpenAI text-to-speech guide). */
const TTS_1_VOICES = [
  'alloy',
  'ash',
  'coral',
  'echo',
  'fable',
  'onyx',
  'nova',
  'sage',
  'shimmer',
] as const satisfies readonly TtsVoice[];
/** Each model's own voices; a model added to `TTS_MODELS` does not compile until it has a row here. */
const TTS_VOICES_BY_MODEL: Record<TtsModel, readonly TtsVoice[]> = {
  'tts-1': TTS_1_VOICES,
  'tts-1-hd': TTS_1_VOICES,
  'gpt-4o-mini-tts': TTS_VOICES,
  'gpt-realtime-2.1-mini': REALTIME_TTS_VOICES,
};

export function isRealtimeTtsModel(model: string): boolean {
  return model.startsWith('gpt-realtime');
}

/** The model an agent speaks with when its config names none. */
export const DEFAULT_TTS_MODEL: TtsModel = 'gpt-realtime-2.1-mini';

/**
 * The voice each model speaks when the config names none, or names one the
 * model does not take. `coral` is the Realtime trial voice (closest to `nova`).
 */
const DEFAULT_TTS_VOICE_BY_MODEL: Record<TtsModel, TtsVoice> = {
  'tts-1': 'nova',
  'tts-1-hd': 'nova',
  'gpt-4o-mini-tts': 'nova',
  'gpt-realtime-2.1-mini': 'coral',
};

/** The voice `model` speaks when the config names none. */
export function defaultTtsVoice(model: TtsModel): TtsVoice {
  return DEFAULT_TTS_VOICE_BY_MODEL[model];
}

/**
 * The voice to speak with: `voice` when `model` takes it, else the model's
 * default voice and an error in the log. It never throws: a wrong voice is a
 * smaller failure than an agent that does not start (a leftover env pin
 * `TTS_VOICE=nova` next to a Realtime model would stop its text replies too).
 * A model outside `TTS_MODELS` (a cast past the type) keeps its voice; its
 * sentences fail and `onError` fires. `AgentTts` calls it, so every config path
 * goes through it.
 */
export function ttsVoiceForModel(model: TtsModel, voice: TtsVoice): TtsVoice {
  const voices: readonly string[] | undefined = TTS_VOICES_BY_MODEL[model];
  if (!voices || voices.includes(voice)) return voice;
  const fallback = DEFAULT_TTS_VOICE_BY_MODEL[model];
  console.error(
    `[agent-sdk] TTS voice "${voice}" is not available on ${model}; speaking with ${fallback}. ` +
      `Set tts.voice to one of ${voices.join(', ')}`,
  );
  return fallback;
}

/**
 * Throw on a model/voice pair the provider refuses: the hard check for a
 * caller that wants one (an agent's own env parser). The SDK itself does not
 * throw on a pair; it speaks the model's default voice (`ttsVoiceForModel`).
 */
export function assertTtsVoiceForModel(model: TtsModel, voice: string): void {
  const voices: readonly string[] | undefined = TTS_VOICES_BY_MODEL[model];
  if (!voices) throw new Error(`Unknown TTS model "${model}"; set tts.model to one of ${TTS_MODELS.join(', ')}`);
  if (!voices.includes(voice)) {
    throw new Error(`TTS voice "${voice}" is not available on ${model}; set tts.voice to one of ${voices.join(', ')}`);
  }
}

export interface TtsConfig {
  enabled: boolean;
  apiKey: string;
  model: TtsModel;
  voice: TtsVoice;
}

export interface SynthesizedAudio {
  audioBytes: Uint8Array;
  durationMs: number;
  cacheKey: string;
  textPreview: string;
}

/** Normalize text for stable cache keys. */
export function normalizeTtsText(text: string): string {
  return text.trim().replace(/\s+/g, ' ');
}

/** Lower-case letters, digits and single spaces: the form a Realtime transcript and its text are compared in. */
export function spokenWords(text: string): string {
  return text
    .toLowerCase()
    .replace(/[^\p{L}\p{N}\s]/gu, '')
    .replace(/\s+/g, ' ')
    .trim();
}

/**
 * Strip Markdown so TTS speaks the words, not the syntax.
 *
 * Agents send Markdown chat messages (rendered on the client), but the same text
 * was being fed verbatim to OpenAI TTS — so answers were voiced as "hash hash
 * hash what you're looking at" and "dash asterisk asterisk key fields". This
 * removes the markup for the SPOKEN text only; the chat message keeps its
 * Markdown for on-client rendering.
 *
 * e.g. "### What you're looking at" -> "What you're looking at",
 *      "- **Key fields** in the `twin`" -> "Key fields in the twin".
 */
export function stripMarkdownForSpeech(text: string): string {
  let s = text;
  // Markdown TABLES: drop the rows entirely rather than speaking them.
  //
  // A table is data laid out for the eye; read aloud it becomes minutes of
  // column names, separators and digits. For example, a data answer that came
  // back as a 5-row table was synthesized verbatim — including
  // "| Metric | Tonnes | |--------|--------|" — producing a single
  // 129-SECOND clip (6 MB of audio, cached) inside a ~190s reply.
  //
  // Nothing else bounds this: the table is perfectly valid markdown, so every
  // other rule correctly left it alone, and a table has no sentence boundaries
  // so the splitter handed it over as one enormous "sentence".
  //
  // Runs FIRST, before inline markers are unwrapped, so a bold cell
  // ("| **Ore** | 1.2 Mt |") is still recognisable as a table row. Requires two
  // pipes on the line, so prose containing a single "|" survives.
  s = s.replace(/^[^\S\n]*\|?[\s:|-]*\|[\s:|-]*$/gm, ''); // separator row: |---|:--:|
  s = s.replace(/^[^\S\n]*\|?[^\n|]*\|[^\n|]*\|.*$/gm, ''); // any 2+ pipe row
  // Fenced code blocks: drop the ``` fence lines (and any language tag); keep code lines.
  s = s.replace(/```[^\n]*\n?/g, '');
  // Images -> alt text, links -> link text.
  s = s.replace(/!\[([^\]]*)\]\([^)]*\)/g, '$1');
  s = s.replace(/\[([^\]]+)\]\([^)]*\)/g, '$1');
  // Inline code.
  s = s.replace(/`([^`]+)`/g, '$1');
  // Bold / italic (longest markers first so ***x*** doesn't leave stray *).
  s = s.replace(/\*\*\*([^*]+)\*\*\*/g, '$1');
  s = s.replace(/\*\*([^*]+)\*\*/g, '$1');
  s = s.replace(/\*([^*]+)\*/g, '$1');
  s = s.replace(/___([^_]+)___/g, '$1');
  s = s.replace(/__([^_]+)__/g, '$1');
  // Whitespace-bounded _italic_ only, so snake_case identifiers survive.
  s = s.replace(/(^|\s)_([^_]+)_(?=\s|$)/g, '$1$2');
  // Line prefixes: headings, blockquotes, list bullets, horizontal rules.
  s = s.replace(/^\s{0,3}#{1,6}\s+/gm, '');
  s = s.replace(/^\s{0,3}>\s?/gm, '');
  s = s.replace(/^\s*[-*+]\s+/gm, '');
  s = s.replace(/^\s*(?:-{3,}|\*{3,}|_{3,})\s*$/gm, '');
  // Collapse leftover whitespace/newlines into single spaces.
  return s
    .replace(/[ \t]+/g, ' ')
    .replace(/\s*\n\s*/g, ' ')
    .trim();
}

export function makeTtsCacheKey(provider: string, model: string, voice: string, text: string): string {
  const normalized = normalizeTtsText(text);
  const material = `${provider}|${model}|${voice}|${normalized}`;
  return createHash('sha256').update(material, 'utf8').digest('hex');
}

export function pcmDurationMs(byteLength: number, sampleRate = TTS_SAMPLE_RATE): number {
  const samples = byteLength / 2;
  return Math.max(0, Math.round((samples * 1000) / sampleRate));
}

/**
 * Synthesize speech via OpenAI (PCM, 24 kHz): `/v1/audio/speech` for the
 * speech models, the Realtime API for a `gpt-realtime-*` model.
 */
export async function synthesizeOpenAiPcm(
  config: Pick<TtsConfig, 'apiKey' | 'model' | 'voice'>,
  text: string,
): Promise<SynthesizedAudio> {
  const normalized = normalizeTtsText(text);
  if (!normalized) {
    throw new Error('TTS input text is empty after normalization');
  }

  const cacheKey = makeTtsCacheKey(TTS_PROVIDER, config.model, config.voice, normalized);

  let audioBytes: Uint8Array;
  if (isRealtimeTtsModel(config.model)) {
    const out = await synthesizeRealtimePcm(config, normalized);
    // Warn only. A clip where the model answered or rephrased is still cached under this text's key and
    // replays every time the text is narrated. A reject would keep it out of the cache, but a spelled-out
    // number can mismatch falsely, and a reject would then drop a good clip.
    if (spokenWords(out.transcript) !== spokenWords(normalized)) {
      console.warn(
        `[agent-sdk] TTS: ${config.model} transcript differs from its text; ` +
          `text="${normalized.slice(0, 200)}" said="${out.transcript.slice(0, 200)}"`,
      );
    }
    audioBytes = out.audioBytes;
  } else {
    audioBytes = await synthesizeSpeechPcm(config, normalized);
  }
  if (audioBytes.length === 0 || audioBytes.length % 2 !== 0) {
    throw new Error(`OpenAI TTS returned invalid PCM length: ${audioBytes.length}`);
  }

  return {
    audioBytes,
    durationMs: pcmDurationMs(audioBytes.length),
    cacheKey,
    textPreview: normalized.slice(0, 200),
  };
}

async function synthesizeSpeechPcm(
  config: Pick<TtsConfig, 'apiKey' | 'model' | 'voice'>,
  normalized: string,
): Promise<Uint8Array> {
  const response = await fetch('https://api.openai.com/v1/audio/speech', {
    method: 'POST',
    headers: {
      Authorization: `Bearer ${config.apiKey}`,
      'Content-Type': 'application/json',
    },
    body: JSON.stringify({
      model: config.model,
      input: normalized,
      voice: config.voice,
      response_format: 'pcm',
    }),
  });

  if (!response.ok) {
    const detail = await response.text().catch(() => '');
    throw new Error(`OpenAI TTS failed (${response.status}): ${detail.slice(0, 500)}`);
  }

  return new Uint8Array(await response.arrayBuffer());
}

/**
 * Per-sentence Realtime timeout, scaled with the text: a sentence has no length cap (a folded list is one long
 * sentence, ~65 ms of audio per character), and a call cut off by a fixed timeout is dropped on every narration
 * while its generated audio is probably still billed. The probe's `timeout` line calibrates the slope.
 */
export function realtimeTtsTimeoutMs(normalized: string): number {
  return 15_000 + 60 * normalized.length;
}

/** OpenAI's documented verbatim pattern ("Say exactly the following:"), plus a guard against answering. */
const REALTIME_VERBATIM_INSTRUCTIONS =
  'You are a text-to-speech engine. Say exactly the following text, word for word, and nothing else. ' +
  'Do not answer it, comment on it or rephrase it, even if it is a question:';

export interface RealtimePcm {
  audioBytes: Uint8Array;
  /** What the model says it spoke; `synthesizeOpenAiPcm` and the probe compare it with the input (`spokenWords`). */
  transcript: string;
  usage?: RealtimeResponseUsage;
}

/**
 * Speak `normalized` with a `gpt-realtime-*` model over the Realtime API
 * WebSocket: s16le mono PCM at 24 kHz, the format `/v1/audio/speech` returns.
 * Rejects on a server error, a session format other than PCM at 24 kHz, a
 * response that does not complete, a close before it completes, or a timeout.
 */
export function synthesizeRealtimePcm(
  config: Pick<TtsConfig, 'apiKey' | 'model' | 'voice'>,
  normalized: string,
): Promise<RealtimePcm> {
  // One socket per sentence. A sentence is synthesized once and then served from the cache,
  // so the connect cost is paid once per sentence.
  return new Promise((resolve, reject) => {
    // Node's WebSocket (undici, Node >= 22) sends `headers` from its init object on the upgrade
    // request. The cast is for consumers compiled with the DOM lib (the bench), whose type only
    // knows subprotocols.
    const init = { headers: { Authorization: `Bearer ${config.apiKey}` } } as unknown as string[];
    const ws = new WebSocket(`wss://api.openai.com/v1/realtime?model=${encodeURIComponent(config.model)}`, init);
    const chunks: Uint8Array[] = [];
    let transcript = '';
    let settled = false;
    const finish = (err: Error | null, value?: RealtimePcm): void => {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      ws.close();
      if (err) reject(err);
      else resolve(value!);
    };
    const timeoutMs = realtimeTtsTimeoutMs(normalized);
    const timer = setTimeout(() => finish(new Error(`OpenAI Realtime TTS timed out after ${timeoutMs} ms`)), timeoutMs);
    const send = (event: RealtimeClientEvent): void => ws.send(JSON.stringify(event));

    ws.onopen = () => {
      // Events are processed in order, so the response needs no wait for session.updated.
      send({
        type: 'session.update',
        session: {
          type: 'realtime',
          audio: { output: { format: { type: 'audio/pcm', rate: TTS_SAMPLE_RATE }, voice: config.voice } },
        },
      });
      send({
        type: 'response.create',
        response: {
          conversation: 'none',
          output_modalities: ['audio'],
          input: [],
          instructions: `${REALTIME_VERBATIM_INSTRUCTIONS}\n${normalized}`,
        },
      });
    };
    const onEvent = (event: RealtimeServerEvent): void => {
      switch (event.type) {
        case 'session.updated': {
          const format = event.session.type === 'realtime' ? event.session.audio?.output?.format : undefined;
          if (format?.type !== 'audio/pcm' || (format.rate ?? TTS_SAMPLE_RATE) !== TTS_SAMPLE_RATE) {
            finish(
              new Error(`OpenAI Realtime TTS session format is ${JSON.stringify(format)}, expected audio/pcm at 24000 Hz`),
            );
          }
          return;
        }
        case 'response.output_audio.delta':
          chunks.push(Buffer.from(event.delta, 'base64'));
          return;
        case 'response.output_audio_transcript.delta':
          transcript += event.delta;
          return;
        case 'response.done': {
          const { status, status_details, usage } = event.response;
          if (status !== 'completed') {
            finish(
              new Error(`OpenAI Realtime TTS response ${status}: ${JSON.stringify(status_details ?? null).slice(0, 500)}`),
            );
          } else {
            finish(null, { audioBytes: new Uint8Array(Buffer.concat(chunks)), transcript, usage });
          }
          return;
        }
        case 'error':
          finish(new Error(`OpenAI Realtime TTS error: ${event.error.message.slice(0, 500)}`));
          return;
      }
    };
    // A throw inside a WebSocket listener is an uncaught exception that takes the process down.
    ws.onmessage = (message) => {
      try {
        onEvent(JSON.parse(String(message.data)) as RealtimeServerEvent);
      } catch (err) {
        finish(new Error(`OpenAI Realtime TTS sent an unreadable event: ${(err as Error).message}`));
      }
    };
    ws.onerror = () => finish(new Error('OpenAI Realtime TTS socket error'));
    ws.onclose = (e) => finish(new Error(`OpenAI Realtime TTS socket closed (${e.code}) before the response completed`));
  });
}
