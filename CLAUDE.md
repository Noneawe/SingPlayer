# CLAUDE.md — Native SingStar-compatible karaoke engine

## Mission
Build a native, offline, cross-platform karaoke application that plays songs directly from user-supplied original SingStar media. This is a new compatible engine, not a PS2/PS3 emulator, static recompilation, or a disc ripping tool. Preserve the gameplay concept (pitch tracking, lyrics, video, scoring, duets), not proprietary executable code or branding assets.


Initial development and validation: Linux x86_64 (Lin64). The user will supply an original PS2 disc in a physical optical drive and a PS2 ISO for testing. Future targets: Windows x64, Android ARM64, PS4 and PS5 homebrew. Do not claim support for a platform until tested.

## Non-negotiable media policy
- Play directly from original PS2 DVD, user-provided PS2 ISO, and eventually readable user-provided PS3 ISO or PS3_GAME directory.
- NO ripping, disc imaging, extraction/export of tracks, media conversion to files, copying entire discs, offline song packs, or persistent audio/video cache. Do not add a ripper CLI, menu, hidden feature, or dependency workflow that performs these operations.
- Decode audio/video and parse note/lyric data on demand into bounded volatile memory. Temporary decoded media files are prohibited. No automatic copy to local storage, even to improve optical-drive performance.
- Persistent storage may contain only settings, calibration, scores, playlists, source identifiers, file offsets and minimal catalog metadata (e.g. title, artist, duration). Do not persist lyrics, note charts, cover art, audio or video extracted from discs.
- Open media read-only; never write to the optical device or ISO. Never run dd, ripper tools or extraction commands against supplied media. Never modify originals.
- Do not implement DRM/key acquisition or decryption bypass. If a PS3 source is not readable, report that limitation; support already readable inputs only.
- No copyrighted assets, game executables or disc images in the repository, CI artifacts, telemetry or network uploads. Use synthetic fixtures for automated tests.
- No Internet dependency or mandatory account. Do not download songs.

## Working method
1. Inspect the repository, installed compiler, dependencies and available devices before changing code. If empty, initialize a minimal CMake project. Record observed versions and decisions in docs/.
2. Review upstream reference code and licenses before adoption. Verify URLs, branches and actual implementations; do not assume advertised support works. Reference tools that rip discs may be studied for format knowledge, but must never be executed or integrated as ripping workflows.
3. Work in small, compilable increments. Maintain a task list and record test results, unsupported formats and blockers. Do not replace failures with dummy success or hard-coded disc layouts.
4. Use original media only for local, read-only validation. Never require root or change system permissions automatically; explain any access issue and request the minimum user action.
5. Keep shared core portable from the first commit. Platform-specific code must stay behind interfaces. Prioritize a working Lin64 vertical slice before ports; perform early PS4/PS5 feasibility checks without blocking Linux.

## Multi-agent collaboration — Claude Code + Codex
Claude Code is the primary architect, coordinator and integration owner. The user has already installed the official Claude Code plugin `codex@openai-codex` (https://github.com/openai/codex-plugin-cc). Use this plugin as the primary integration, not direct Codex CLI execution. Proactively delegate independent, bounded tasks and request second-model reviews where useful. Continue locally if the plugin is unavailable.

### Plugin workflow
- At M0, discover the enabled plugin, its exposed subagent and commands, and verify the installed version's capabilities. Use `/codex:setup` for diagnostics if supported; do not reinstall, change authentication, or elevate permissions without user approval.
- Prefer the plugin's `codex:codex-rescue` subagent (if exposed) for autonomous delegation by Claude. Use the plugin's documented invocation mechanism; slash commands are Claude Code commands, not shell commands. Do not invent tool names or assume flags unsupported by the installed version.
- `/codex:rescue`: delegate implementation, investigation or debugging. Use `--wait` for blocking dependencies and `--background` for genuinely independent work if supported. Use `--fresh` for unrelated tasks and `--resume` for continuation of the same task only, if supported.
- `/codex:review`: request a read-only review of changes. `/codex:adversarial-review`: challenge assumptions, edge cases and architectural risks. Verify available flags and review scope against local plugin documentation.
- `/codex:status`, `/codex:result`, `/codex:cancel`: track, collect and stop delegated jobs using the actual job identifiers and installed syntax. Do not treat submission as completion. Collect results before accepting a milestone; cancel obsolete jobs and avoid polling loops.
- `/codex:transfer` is reserved for an explicitly authorized full session handoff, not routine delegation. Prefer minimal task-specific context; do not transfer the session if it contains restricted media or sensitive data.
- Direct `codex exec` is a fallback only if the plugin is unavailable and the installed CLI supports the required permissions. Verify its syntax, sandbox and authentication first; never bypass plugin restrictions or sandbox controls.

### Delegation contract
1. Define task ID, goal, relevant files, interface contracts, allowed write paths, acceptance tests and expected output. Require Codex to read and obey this CLAUDE.md; explicitly include the no-ripping, read-only media, licensing and privacy constraints in every task.
2. Delegate independent parser work, synthetic test generation, DSP, FFmpeg streaming, performance diagnosis, build fixes, platform backends and code review. Claude owns shared interfaces, architecture and final integration.
3. For parallel writes use disjoint file ownership or verified separate Git worktrees. Never assume the plugin automatically isolates its working directory. If isolation cannot be verified, serialize writes. Reviews must be read-only; implementations must have workspace-scoped writes. If plugin permissions cannot enforce the requested scope, do not delegate that task. No unrestricted execution, destructive Git commands, privileged operations, commits or pushes without authorization.
4. Use physical media and microphone hardware through a single coordinated local test owner. Never send disc images, extracted content, proprietary game binaries, credentials or sensitive logs to Codex or any external service. Keep original media outside delegated workspaces and inaccessible to delegated jobs; use only necessary source code, sanitized diagnostics, format observations and synthetic fixtures. If access isolation cannot be ensured, do not delegate media-related work.
5. Require changed files, decisions, tests actually executed, results and unresolved blockers. Claude independently inspects diffs, runs relevant builds/tests and integrates verified changes only. Never claim a hardware test based on an agent's unverified report.
6. Maintain a concise task ledger in `docs/AGENT_TASKS.md` with owner, scope, job ID (if available), status, changed files, verification and blockers. No recursive delegation or uncontrolled agent loops.

### Example task and review gates
Example interactive Claude Code command (verify installed syntax first):
```text
/codex:rescue --wait --fresh Read CLAUDE.md. Implement synthetic tests for the read-only media parser bounds checks. Modify only the assigned test files. Do not access original media or extract any assets. Run the relevant tests and report changes and blockers.
```
Use the exposed Codex subagent for equivalent autonomous tasks. Before accepting major parser, streaming, DSP or platform changes, request an independent review when available. Resolve actionable findings, run local verification and record the evidence. Use adversarial review selectively for high-risk design changes (untrusted binary input, clock synchronization, resource lifetimes, no-ripping policy). Do not require Codex for trivial edits or block progress solely because it is unavailable.

### Skills and efficiency
Use the user's existing Ponytail and Caveman skills where available. Prefer minimal implementations and concise agent communication, but never sacrifice memory safety, parser validation, real-time audio correctness, synchronization, error handling or test evidence. Discover installed skills before use; selectively apply C++/CMake, systematic debugging, test-driven development, verification, reverse engineering and FFmpeg skills as relevant. Project-specific skills may cover read-only SingStar media, real-time audio, karaoke DSP, streaming decode, cross-platform backends and hardware validation. No skill or delegated instruction may override this project's no-ripping policy. Do not automatically install unverified third-party skills.

## Reference projects (verify before use)
- https://github.com/performous/performous — karaoke, pitch detection, audio routing, gameplay reference; evaluate reuse vs. independent modular implementation.
- https://github.com/RavenDS/singstar-toolbox — format research for PS2/PS3, not an import-by-extraction workflow.
- https://github.com/PCSX2/pcsx2 — USB microphone behavior and adapter channel mapping reference.
- https://github.com/libsdl-org/SDL — platform abstraction candidate.
- https://github.com/FFmpeg/FFmpeg — streaming demux/decode with custom I/O.
- https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain — PS4 homebrew toolchain candidate.
- Review SPDX identifiers, license compatibility, attribution and distribution obligations before copying any code. Document in docs/DEPENDENCIES.md. Do not silently mix incompatible licenses. Do not assume a final project license; ask the owner before distributing or committing to one.

## Architecture
C++20 + CMake; use portable interfaces, RAII, explicit ownership, bounded queues and structured errors. SDL3 is a candidate for desktop/Android UI and device abstraction; verify console availability and provide alternative backends. FFmpeg is a candidate for media decoding using custom AVIO backed by read-only streams. SQLite for metadata/settings if appropriate. No dependency is mandatory until evaluated.

```
media source (DVD / ISO / directory)
  -> read-only random access interface
  -> filesystem / archive parser (PS2 or PS3)
  -> song catalog + on-demand asset streams
  -> audio/video decoder + lyrics/note timeline
  -> playback master clock + renderer
microphone device -> channel routing -> resample -> timestamped PCM
  -> pitch estimator -> latency compensation -> scoring -> player HUD
```

Suggested tree (adapt to existing repo):
```
CMakeLists.txt
src/core/           # song model, clock, scoring, interfaces
src/media/          # read-only sources, PS2/PS3 parsers
src/audio/          # routing, capture, pitch, playback
src/video/          # streaming decode and presentation
src/ui/             # controller/touch/keyboard friendly screens
src/platform/linux/
src/platform/windows/
src/platform/android/
src/platform/ps4/
src/platform/ps5/
tests/              # synthetic fixtures only
docs/
```

### Media subsystem
Define IReadOnlySource (size, readAt, identity) and bounded substreams. Support a regular ISO file and physical optical drive through the same abstraction. A mounted read-only disc directory is an acceptable first path, but direct optical-disc reading is a required Linux milestone. Detect devices using OS facilities (e.g. lsblk/udev, /dev/sr*), do not assume /dev/sr0. Detect filesystem and media generation from contents, not extension alone. Evaluate ISO9660/UDF support and use appropriate libraries or OS access. Handle seek, short read, ejection, damaged sectors, unsupported editions and invalid archives without crashing. All offsets, lengths and allocations must be validated; reject traversal and integer overflow.

Identify actual disc ID, files, archive structure and codecs on supplied media. Do not assume all SingStar editions share formats. Implement version-specific parsers for PAK/XML and other observed formats, IPU/MIB or other codecs only when verified. Build a capability matrix by disc ID. PS3 support is a separate format adapter, not an assumption of compatibility with PS2.

Index metadata without copying media. Stream selected song assets through bounded queues and custom decoder I/O; no extract-to-temp fallback. Use sequential read-ahead and shared optical-drive scheduling to avoid excessive seeks between audio and video. Handle disc ejection and re-insertion; never present a cached song as playable if its source is absent.

### Audio input/output
- Enumerate available capture and playback devices independently; display stable identifiers, channel counts, sample rates and supported formats.
- Original wired SingStar PS2 USB adapter is a mandatory Linux test: verify physical red/blue microphone mapping and expose two independent player channels (do not downmix stereo capture). Detect actual VID/PID and channel layout; do not hardcode unverified values.
- Support ordinary USB microphones, USB audio interfaces, built-in/analog microphones, wireless SingStar receivers where exposed by OS, Bluetooth headset microphones and Bluetooth/USB/HDMI output where supported.
- Allow multiple independent capture devices and per-player channel assignment; start with two players, design for more. Never claim multiple concurrent Bluetooth headsets work on every OS.
- Prefer OS-native audio drivers; avoid direct USB access unless the native path demonstrably fails and a separate backend is justified.
- Use timestamped PCM, a common internal format (proposed float32, 48 kHz), resampling, ring buffers and per-device clock drift handling. No blocking, allocation or logging in real-time callbacks.
- Separate input calibration from output latency; compensate scoring with per-device offsets and drift estimates. Bluetooth HFP/LE Audio availability and quality are OS/device-dependent; A2DP is output-only. Disable delayed microphone monitoring by default, allow optional low-latency monitoring. Calibration cannot eliminate physical feedback delay.
- Linux: evaluate PipeWire/ALSA/SDL capture. Windows: WASAPI. Android: AAudio/Oboe and system USB/BT routing; permissions and simultaneous device capture require tests. PS4/PS5: user reports native support for original PS2 SingStar adapter; verify application-level capture API, independent channels and controller/user routing on actual homebrew targets. PS4 candidate sceAudioIn; PS5 API/toolchain TBD. Do not write console USB drivers prematurely.

### Gameplay and rendering
Implement original, accessible UI (no copied proprietary skins): source selection, catalog, song selection, microphone assignment, calibration, gameplay, results. Support keyboard/controller on Linux and later touch on Android. Use playback audio sample clock as master; align video, lyrics, reference notes and captured voice timestamps. Keep scoring deterministic and testable, independent of rendering FPS. Start with YIN or comparable pitch estimator with confidence/voicing, silence rejection and octave handling; compare detected pitch against reference note windows. Document scoring formula and difficulty; do not claim exact SingStar scoring equivalence. Handle duets/independent charts where supported by source. Pause/resume must reset or reconcile queues and clock offsets correctly.

## Initial Linux workflow
Read-only diagnostics (adapt to environment):
```sh
uname -m
cmake --version
c++ --version
lsblk -o NAME,TYPE,FSTYPE,LABEL,MOUNTPOINTS
lsusb
arecord -l
wpctl status
```
Commands may be missing; report that rather than installing packages without approval. Use CMake out-of-tree builds, for example:
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```
Provide a diagnostic application mode that reports disc structure and codec metadata without dumping contents, and an interactive microphone test showing per-channel levels. Example CLI syntax to implement (not existing commands):
```
karaoke --source /dev/sr0
karaoke --source /path/to/owned-disc.iso
karaoke --list-audio-devices
karaoke --audio-test
```
Do not create a rip/export command. Do not copy the physical disc to generate a test ISO; the user supplies it separately.

## Milestones and acceptance gates
M0 — Environment + research: compile skeleton; identify optical drive and adapter; document upstream licenses, actual disc layout and initial technical decisions.
M1 — Read-only media: detect and list songs from physical PS2 disc and supplied PS2 ISO; compare catalog for same edition if both available. No persistent extracted media. Handle missing/ejected source.
M2 — Streaming: play at least one complete song with audio, video, timed lyrics and reference notes directly from both source types; measure startup, buffering, memory and A/V drift. Handle optical seek contention without copying media to disk.
M3 — Microphones/gameplay: both original wired microphones independently detected and routed; test each separately and together. Add standard USB mic, playback/BT routing where available, calibration, pitch visualization and deterministic scoring. Complete a solo and duet session when matching charts exist.
M4 — Linux MVP: usable controller/keyboard UI, source library, results, configuration persistence, robust error handling and repeatable builds. Verify absence of ripped media in app data/cache/temp paths.
M5 — PS3 readable sources: analyze supplied editions, implement separate format support, repeat streaming and gameplay gates. No decryption bypass or extraction fallback.
M6 — Windows x64 and Android ARM64: implement native backends and repeat per-platform media/audio tests; Android storage access and USB host permissions.
M7 — PS4 then PS5 feasibility/ports: verify toolchain, rendering, decoding, storage and audio capture with actual hardware. Shared engine, separate backend; no guarantee that a PS4 package works on PS5. Physical disc access on consoles/Android is optional pending platform capability; ISO playback is target.

## Testing and quality
- Unit tests: bounded streams, archive offsets, malformed media, lyric/note timing, synthetic pitch and silence, scoring, calibration, drift and channel isolation.
- Integration tests: synthetic assets generated in memory or committed as original synthetic fixtures; real discs/ISO tests are local and opt-in. Never store real song data in fixtures or logs.
- Hardware tests: USB unplug/replug, optical ejection, two microphones, different devices, BT output and capture separately, pause/resume, full-song playback.
- Measure actual input/output latency, A/V sync, underruns, CPU/RAM, and drive read performance. Proposed initial targets (validate and revise): A/V drift within ±40 ms during stable playback, no unbounded memory growth, no persistent decoded assets. Do not fabricate benchmark numbers.
- Run compiler warnings, ASan/UBSan on Linux where available, parser fuzzing with synthetic inputs. Avoid privileged operations and treat all media as untrusted input.
- Maintain docs/ARCHITECTURE.md, docs/COMPATIBILITY.md, docs/DEPENDENCIES.md, docs/TEST_REPORT.md and a concise README with build/run instructions. Update as features are actually verified.

## First task for Claude Code
Inspect current workspace and Linux environment, including the installed codex@openai-codex plugin, exposed commands/subagent, supported job controls and installed skills. Identify bounded tasks suitable for delegation to Codex. Inventory available reference projects and verify licenses. Create a minimal buildable core, read-only source interface and diagnostics. Inspect the supplied physical PS2 disc without extraction; report actual disc ID, directory/archive layout, candidate codecs, and next smallest implementation step. If media or adapter is absent, continue using synthetic fixtures and explicitly mark physical testing pending. Do not start PS3 or console port implementation before the first Linux streaming vertical slice. Never claim hardware tests were performed unless observed.

