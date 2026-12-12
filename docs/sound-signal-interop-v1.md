# Sound signal interop v1

The Sound family shares versioned OBS procedures, following Sight's
inventory/snapshot approach. No extra model instance, shared C++ ABI,
network port, caption-text intermediary, or standalone receiver source
is needed. The current contract is in-process, typed, pull-based fanout;
it is not a generic network pub/sub bus or durable event log.

## User-facing routing

On an ordinary input, attach **lll.sound STT** and choose a model.
In **lll.sound TTS**, Speech input -> **STT filter (speech-to-speech)**
lists compatible providers discovered from the same shared inventory
used by external plugins. Parent/filter UUIDs are stable channel IDs;
the visible label is the input/filter's display name. Renaming does
not break a connection. Different instances cannot collide even with
identical display labels. No arbitrary user-entered channel aliases
in this first version.

**Other plugin (text signal)** makes the TTS source an explicit writable
destination. It does not generate audio until a caller submits text.
Select any backend and voice. Local synthesis is the default allowed
path. Edge/TikTok require the separate cloud permission checkbox.
Neither selecting a destination nor reading a snapshot grants permission
to send microphone-derived text to a remote service.

The direct STT link speaks only new finals in sequence (8 queued max).
The external mode accepts explicit calls, with caller-owned event
deduplication. Both modes are stopped by OBS disable/deactivate or
Stop speech; backend/voice/input changes clear queued work. Direct
TTS-as-STT input is rejected; acoustic or virtual loopback is not detected.

## STT runtime guidance

In STT Properties, **Refresh recognition status** reads the attached
filter's local worker state and actual selected device. It identifies
unset or unavailable model paths (including required Zipformer files),
missing runtime paths (including the experimental Moshi executable and model tree), backend/load errors, disabled/detached filters,
loading, inference/resampler/worker errors and mute suppression observed
by capture. A generic load failure can still require the OBS log; the
path diagnosis is performed only after the native backend fails to open,
and file existence is not model validation. Ready means capture admission
is open, not that speech is arriving or a fresh transcript exists.

The additive read-only `sound_stt_runtime_v1` procedure returns strings
reason, status and device. Its load outcome is tagged with the existing
model configuration revision. It does not alter the established
transcript procedure contracts, relay behavior or model selection.
No filesystem access, model load, mutex acquisition or formatting is
added to the audio callback. Audio is unchanged, including on failure.
Quick enable/disable or detach/attach pairs can coalesce at the worker;
the existing discontinuity reset restores capture admission for a still
current ready session.

## Inventory and read boundary

C++17 clients may include `src/interop/sound_signal_client.hpp`.
Only libobs is needed, no linkage to Sound itself. A client can enumerate
with `sound_signals::discover()`, then read and enqueue by stable
channel. The same common code drives the built-in STT picker, rather
than reimplementing discovery in every consumer.

C or C++ clients may call these OBS procedures on a referenced existing
Sound STT, TTS, native YAMNet or Micro VAD endpoint. For inventory, pass
caller-owned `obs_data_t*` in the calldata `inventory` field:
`sound_signal_list_v1`. Result contains integer version=1 and
`channels` array, with channel, label, kind, enabled, relay_safe,
read_proc and write_proc. Kinds: transcript, classification, speech.
Discoverable does not imply ready, writable, or active. A disabled
entry remains discoverable but reads unavailable. No file transfer,
model load, or scene changes in discovery.

`sound_signal_read_v1` inputs:
- channel: UUID for TTS; parent UUID/filter UUID for STT, YAMNet and Micro VAD.
- stream: final or latest (transcript), latest or category (classification),
  latest (speech status).
- category: category name when reading a classification category score;
  empty/omitted otherwise.

Outputs: kind, connected, available, status, text, final, sequence,
revision, label, score, completed, failed. Check kind and available
before using data. Transcript final snapshots use the existing v1
complete utterance contract; latest uses v2 live revisions. Revision
advances for changed partials and finals, sequence only for complete
phrases. Classification latest sequence is the number of inferred
windows; per-category score uses the existing category lookup.
Speech completed and failed counters report actual synthesis outcomes,
not delivery acceptance. Existing individual producer procedures
remain supported, including YAMNet's category inventory.

### Micro VAD advisory classification

An explicitly selected `micro_vad` filter is discoverable through the same
version-1 inventory. Its kind is `classification`, with
`read_proc=sound_micro_vad_read_v1`. The latest stream and the single
case-sensitive category `Voice activity` return the smoothed raw
Micro VAD score divided by 255, the cumulative score count as sequence,
and the label `Voice activity`. No calibrated probability or categorical
speech decision is implied. Unknown categories (including YAMNet's
`Speech`) and unsupported streams return unavailable, not a substitute
category. Disabled, detached, stale and faulted producers remain fail-closed.
The existing YAMNet taxonomy and procedure routing are unchanged.

A separately compiled OBS client can discover and read either detector
without owning its runtime. Existing consumers that restrict source IDs
or require a YAMNet-specific category inventory need an explicit adapter;
this contract does not automatically add new UI choices to those plugins.

Reads copy snapshots, do not consume them or invoke inference.
Multiple independent clients can read the same channel. Unknown IDs,
disabled/detached filters, missing procedures, mismatched stream types
and expired results fail closed. Retain saved IDs rather than silently
picking a replacement. Discovery is for properties/control threads;
call snapshot reads on control/worker paths, never on the realtime audio
callback. The existing TTS polling path checks every 100 ms and
revalidates the owning input/filter. It remains latest-value delivery,
not lossless phrase history.

## Text reception

`sound_tts_enqueue_v1(in string text, out bool accepted)` called on
the selected TTS source, or `sound_signals::enqueue(channel,text)`.
Only 1–16384 bytes of nonempty valid UTF-8 accepted. Requires active,
enabled destination set to Other plugin mode, valid backend, available
queue slot, and cloud consent if applicable. The returned bool means
queued, not audio delivered. Callers must not blindly retry accepted
messages. Queue is bounded FIFO, caller owns external event IDs.
No arbitrary external network access. Intended for trusted in-process
plugins, not isolation against hostile native code.


This API is available in the opt-in public-linux-expanded profile. The independent native OBS client test passed; see RELEASE_STATUS.md for the combined qualification boundary.

### Native source actions for TTS

The unified TTS source additionally implements the optional local
`mqr_source_actions_v1(out string json)` and
`mqr_source_action_v1(string id, out bool accepted)` procedures.
The fixed IDs are `speak` (Speak configured local phrase) and
`stop` (Stop speech). Speak is admitted only for active, enabled manual
input with a valid selected local backend/voice, valid committed text, and
no pending manual phrase. Cloud backends, STT relay and plugin text input
are not triggered by this action. Their existing explicit input paths
are unchanged. Stop cancels the generation and pending manual/relay
queue; later producer events can still enqueue new speech.
No arguments, arbitrary text, new network endpoint or model work on the
caller thread are introduced. Acceptance is admission, not synthesis or
playback completion; inspect the existing status counters for outcomes.

Run `tests/verify-tts-actions.sh <built-module> [data-directory]` with
`SOUND_READER_PYTHON` and `SOUND_READER_ASSETS` pointing to the existing
Piper-capable reader. It starts an isolated CPU reader with a separate
Unix socket, exercises the actual source and captures audio through
libobs, then runs the existing monitored-text regression. On 2026-11-30
the new action test and manual-text validation passed; the actual Piper
test passed playback, deduplication, update, disabling and cancellation
with no failed utterances. No installed service or module was replaced.
Full multi-backend/combined suite and cross-platform qualification were
not repeated for this change.

### Strict local-only text reception (optional extension)

Local-first consumers such as Soma use two additional procedures on the
existing unified TTS source:

- `sound_tts_local_route_v1(out bool available, out string backend)`:
  current route admission snapshot (plugin input mode, active, enabled,
  local backend, not stopping, queue capacity). Backend is the fixed
  configured engine ID. Availability is not model health or playback.
- `sound_tts_enqueue_local_v1(in string text, out bool accepted)`:
  same bounded UTF-8 and queue contract as the original enqueue, but
  cloud backends are refused even if the source has cloud permission.

The local-only check and enqueue occur under the existing configuration
mutex. Backend/voice/input changes retire queued work through the existing
generation mechanism. Consumers must not fall back to the cloud-capable
v1 enqueue when the new procedure is absent or rejects a request.
The original `sound_tts_enqueue_v1` remains unchanged for other consumers.
Status counters remain source-wide, not per-message receipts.

The real Piper audio test (local_delegate mode in verify-tts-obs.cpp)
passed on the expanded Linux profile. It also verified cloud refusal
after switching the test source to Edge with cloud permission enabled.
Soma's separately compiled native consumer verified actual nonzero
Piper audio and the same refusal. No global installation or service
replacement; other backends and platforms not qualified here.

### Optional local speech request outcomes

The existing local-only admission proc remains unchanged. New callers
can use `void sound_tts_enqueue_local_ticket_v1(in string text, out bool accepted, out int request)`
and `void sound_tts_request_status_v1(in int request, out string state)`.
The same active, enabled, explicit plugin-input destination and local
backend restrictions apply. Positive request IDs are source-instance
local and distinct for each accepted phrase, not shared cancellation
epochs. Up to eight queued phrases and one running phrase; latest
16 ticket outcomes retained in memory without phrase text. States:
queued, running, audio_submitted, failed, cancelled, unknown.
Audio_submitted means all spoken chunks finished clocked OBS audio
submission, not audience audibility. Failure/cancellation may occur
after earlier chunks were submitted. Terminal outcomes are immutable
until eviction. Stop, disable, deactivation or incompatible settings
changes cancel outstanding requests; unknown is not failure.
No new cloud authorization, provider fallback or automatic retry.
The source's real Piper and local delegation regression covers
legacy admission, independent queued tickets and terminal retention.

### Optional recognition-triggered interruption (local plugin input)

For a TTS source in **Text from another plugin** mode with a local
backend, enable **Interrupt speech when new microphone recognition
begins** and select the existing stable parent/filter transcription
channel. The option defaults off. Use an isolated microphone and
headphones; this is not acoustic echo cancellation.

The existing 100 ms source tick reads the selected provider's v2
latest transcript, requiring a connected ready provider and a fresh
nonempty valid partial. Attachment, reset, unavailable producer and
sequence rollback establish a new baseline. A partial run is consumed
once, including while idle; repeated revisions within it do not
repeatedly cancel speech. A new partial while a current generation or
queued requests exist retires that generation and cancels its active
and queued tickets using the existing Stop machinery. No new speech
is enqueued; partial and final text remain available to consumers.
The existing final-only STT relay and explicit local enqueue APIs
are unchanged. Cloud backends do not activate interruption, regardless
of the cloud permission setting. No model call or audio callback
change is introduced by the polling path.

Optional read-only procedure:
    void sound_tts_barge_status_v1(out int interruptions)
The count is source-instance local, incremented only when an event
actually cancels work. It is not an event log, per-ticket receipt,
LLM cancellation contract, or calibrated voice activity detector.
Backends that expose no partials cannot trigger this option.
A slow or suspended video tick can delay/miss latest-value events.
No automatic dialogue submission, acoustic isolation or LLM-side
cancellation is implied. See native-moshi-preflight.md for the real
paired speech qualification.
