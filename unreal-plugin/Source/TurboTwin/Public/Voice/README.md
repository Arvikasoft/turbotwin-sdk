# Voice

Agent text-to-speech playback (consumed automatically, no per-project wiring), and push-to-talk voice input (a project wires a key or button to it).

## Files

| File | Description |
|------|-------------|
| TurboTwinVoicePlaybackSubsystem.h | `UGameInstanceSubsystem` that owns the `chat_audio_event` subscription. Waits for MP presence ready, then subscribes and lazily spawns a `UTurboTwinVoicePlayer` on the **first incoming row**. Rows carrying a `DownloadUrl` are fetched via `UTurboTwinAssetDownloadSubsystem` before being fed to the player; inline rows go straight through. Leaving (or switching) the session stops any in-flight narration along with the subscription; a stopped message never resumes, even if its blob download completes late. Every consumer project gets TTS playback for free. |
| TurboTwinVoiceCaptureSubsystem.h | Push-to-talk input. `StartCapture` / `StopCaptureAndSubmit` / `CancelCapture` record the default microphone, convert to 16 kHz mono PCM16, PUT the clip to the presigned URL from the mp procedure `get_voice_upload_url` and call `submit_voice_message`. Events: `OnCaptureStopped`, `OnVoiceSubmitted`, `OnVoiceFailed`. Off unless `UTurboTwinSettings::bVoiceInputEnabled`. |
| TurboTwinVoicePcm.h | `TurboTwinVoice::ToMonoPcm16`: channel average, box-filter downsampling (linear upsampling for 8 kHz headsets), clamp, int16 LE. Pinned by the `TurboTwin.Voice.PcmConversion` automation test. |
| TurboTwinVoicePlayer.h | Pure playback engine — `PlayAudioRow(row)` (inline bytes / final marker), `EnqueueSentence(row, bytes)` (downloaded blob bytes), and `SkipSentence(row)` (a failed download; records silence so the buffer advances) feed sentences into a `USoundWaveProcedural` + `SpawnSound2D`'d `UAudioComponent`, one per `message_id`, 2D non-spatialized. One narration plays at a time: a row for a newer `message_id` interrupts (stops + finalizes) any still-playing older message, and late rows for superseded messages are dropped. No subscription/download logic. |

## How it fits

The agent SDK writes per-sentence rows into `chat_audio_event` (event table in the multiplayer module). Each row carries **either** a presigned `download_url` (the PCM lives in the `tts-audio` Azure Blob container, `audio_bytes` empty) **or** inline `audio_bytes` (legacy cache rows / broker unavailable). `UTurboTwinVoicePlaybackSubsystem` holds an open subscription and, per row:

- **`DownloadUrl` set** — downloads the PCM through `UTurboTwinAssetDownloadSubsystem` (the same generic transport used for 3D models and thumbnails; the SAS is embedded in the URL, so no auth header is attached), then feeds the bytes to `UTurboTwinVoicePlayer::EnqueueSentence`. The player's `sentence_index`-ordered buffer absorbs out-of-order download completion. If a download fails (retries exhausted, or the short-lived SAS expired before the row was processed), the subsystem calls `UTurboTwinVoicePlayer::SkipSentence` instead, which records a silent entry at that index so the gap can't stall (or leak) the rest of the message — the message still advances and fires `OnNarrationFinished` once every sentence is accounted for.
- **`DownloadUrl` empty** — feeds the row straight to `UTurboTwinVoicePlayer::PlayAudioRow` (inline bytes or the final marker).

Consumer projects do nothing — if the plugin is loaded and a session the user belongs to emits audio, it plays.

## Runtime controls (mute + volume)

The subsystem exposes Blueprint-callable playback controls that consumers can wire to UI:

| API | Behavior |
|-----|----------|
| `SetPlaybackEnabled(bool)` / `IsPlaybackEnabled()` / `IsMuted()` | Hard mute gate. Disabling stops in-flight audio immediately and drops incoming rows (not queued). Not persisted. |
| `SetVolume(float)` / `GetVolume()` | Playback volume, clamped 0.0 to 1.0. Applies immediately to in-flight audio (via `UAudioComponent::SetVolumeMultiplier`) and to future streams. Persisted to `GameUserSettings.ini` (section `TurboTwin.Voice`, key `Volume`), restored on subsystem Initialize. Independent of the mute gate. |

A consumer typically surfaces both in its chat panel header (mute toggle button + volume slider).

Why blob download: keeps binary PCM out of Spacetime on the live path (row history/subscription cost), matching the `tts_cache` blob offload. The download URL's SAS is short-lived (`SAS_TTL_SECS`, 15 min), which is fine for real-time playback but not deferred replay.

Scope in v1: the subsystem subscribes to all `chat_audio_event` rows (`SELECT * FROM chat_audio_event`), relying on the fact that only agents can emit (`require_agent_caller`). If cross-session isolation becomes a concern, tighten the SQL filter to `session_id IN (…my sessions…)`.

## Narration lifecycle signals (for captions / subtitles)

The subsystem exposes two `BlueprintAssignable` events keyed by chat `MessageId`, so a consumer can drive closed captions off the **voice track** rather than off "an agent sent a message":

| Event | Fires when | Mute behavior |
|-------|-----------|---------------|
| `OnNarrationStarted(MessageId)` | The **first** `chat_audio_event` row for a message arrives (once per message). | Broadcast **before** the mute gate, so a muted user still gets captions for voiced messages. |
| `OnNarrationFinished(MessageId)` | The message's narration ends: it plays through to the end, **or** it is interrupted because a newer message started narrating (not `StopAll`/mute). | Does **not** fire while muted (nothing plays); consumers need their own fallback to clear a lingering caption. |

**Caption eligibility is decided by the message tag, not the voice track.** `ChatMessage.tag` (`ETmpChatMessageTagType`: `Standard` / `Caption`, set by the sender via the mp module's `send_agent_chat_message`) is the source of truth for whether a message may show a subtitle at all; these lifecycle events only drive show/hide **timing** for messages that are already caption-eligible. A `Standard` agent message with a voice track (e.g. a spoken Q&A answer) plays audio but must never subtitle, so consumers gate on the tag first and the voice track second.

A worked consumer flow: the chat widget only forwards `Caption`-tagged agent messages to the game mode, which buffers the chat text per message and only makes the subtitle visible on `OnNarrationStarted`, hides it on `OnNarrationFinished`, and uses step/beat-advance fallbacks for the muted case. (A `Caption` message the agent chooses not to voice carries no `chat_audio_event` rows, never fires `OnNarrationStarted`, and therefore never shows; acceptable until silent narration exists.)

## Push-to-talk voice input

The trainee holds a key, speaks and releases. The clip goes client to blob to agent; no audio enters the database and the client never holds a speech-to-text credential:

1. `get_voice_upload_url(presence, session, "audio/pcm;rate=16000")` (procedure, people taking part in the open session only) returns a 5 minute write URL for `{org}/{session}/{presence}-{uuid}.pcm` in the `voice-input` container.
2. The subsystem PUTs the PCM there and calls `submit_voice_message`, which checks the key is the caller's own for that session and the duration is at most 30 s, and emits a pointer-only `voice_message_event`.
3. The session's agent fetches the clip (`get_voice_download_url`), transcribes it and calls `submit_voice_transcript`, which inserts the text as a `Standard` chat message **from the trainee**. The client sees its own message arrive through `my_chat_messages` like typed input; there is no separate "transcript" event.

The session is the chat room the user sees (`USTDBMultiplayerSubsystem::GetChatSessionId`): an open run's own session, otherwise the project's chat room. Voice needs someone to transcribe, so `CanTalkToAgent()` is true only while a connected agent takes part in that room, and a consumer shows its push-to-talk control only then. A room that gains an agent (an onboarding run, or later the project room) gets voice input with no client change.

Limits a consumer should know:

- One utterance at a time: `StartCapture` refuses while the previous one is uploading (about a second).
- Capture stops and submits by itself at 30 s; holds under 0.3 s are dropped as taps.
- The presign cannot cap the blob size. The module checks the declared duration, the agent checks `Content-Length`, and the container deletes clips after a day.
- No microphone (or a device that refuses to open) fires `OnVoiceFailed`; the chat stays usable by text.
- Debugging the format or transcription: console variable `TurboTwin.Voice.SaveClips 1` also writes each utterance to `Saved/TurboTwin/VoiceClips/<time>.pcm` (the exact uploaded bytes) and `.wav`, before and regardless of the upload.
