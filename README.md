# SingPlayer

A native, offline karaoke player that plays songs **directly from original SingStar media you own** — a PS2 disc in your optical drive or a PS2 ISO you supply. It is a new compatible engine written in C++23, not a PS2/PS3 emulator, not a recompilation and not a ripping tool.

> **Status: early prototype (Linux x86_64 only).** Nothing here is claimed to work on other platforms. See the status table and the limitations below.

**Download:** the latest prebuilt Linux build is on the [Releases](../../releases) page. A project page is prepared in `site/` (see below).

## What it does

Songs are read read-only from the source, decoded on demand into bounded volatile memory and played with synchronised video, lyrics, reference notes and live microphone scoring. The menus reuse the game's own data (fonts, textures, scripts) read from the disc into RAM at run time.

| Area | State | Verified how |
|---|---|---|
| Read-only sources: block device or ISO, own UDF reader, PAK catalog | working | two PS2 editions (a disc in the drive and an ISO) |
| Video (IPU/MPEG-2 decoder via FFmpeg bitstream), audio (MIB/ADPCM) | working | full playback runs, 0 decode failures in short runs |
| Lyrics and reference notes (melody XML, UTF-8 variants preferred) | working | synthetic-singer runs on both editions |
| Pitch tracking (YIN) and deterministic scoring | working | unit tests plus runs with a synthetic singer; a real voice has not been scored yet |
| Two-microphone input from the original wired SingStar USB adapter | channel mapping observed (blue = ch0, red = ch1) | live level measurements |
| Game UI: mode screen, song list with covers, setup screens, microphone assignment, results screen, singing HUD | implemented from the disc's own assets; layout is my interpretation | screenshots compared with my own expectations, not with the original game |
| Lua 5.0 VM and SWF player for the game's menu scripts | partial | unit tests, visual checks |
| Remembered settings (players, difficulty, microphone order) | working | temporary-config run |
| PS3 sources | **frozen**: only the plain `.pkf` index reader exists; the song packs are encrypted and this project does not implement key acquisition or decryption bypass | metadata only |
| Windows, Android, PS4, PS5 | not started | — |

Regression checks: 25 unit/integration tests with synthetic fixtures (ASan+UBSan clean), plus a local, opt-in "golden signature" check against your own media (86 signatures; it detects change, not correctness).

### Known limitations
- Audio audibility, long-session A/V drift, full songs with a real singer, key navigation of the whole menu flow and the duet flow with real voices still need a person at the machine (`docs/FULL_RUN_TEST.md`).
- Frame skipping was observed on one disc/drive combination and has not been isolated.
- Lyrics for some songs are stored ASCII-folded in the plain melody file; the newer UTF-8 variants are used when present.
- The HUD and result layouts are my own interpretation, not a verified copy of the original.

## Legal and media policy
- Plays from original media you provide. **No ripping, extraction, export, disc imaging, offline song packs or persistent decoded cache** — none of those features exist and none will be added.
- Media is opened read-only; decoded audio/video/lyrics live only in RAM. Persistent storage is limited to settings, calibration and scores.
- No DRM bypass or key acquisition. No game executables, disc images, screenshots or other copyrighted assets are in this repository; tests use synthetic fixtures.
- "SingStar" is a trademark of its owner; this project is independent and unaffiliated.
- Licensed under the **GNU Affero General Public License v3.0** (see `LICENSE`). Code was written for this project; third-party libraries keep their own licences (FFmpeg, SDL3, zlib, PipeWire — see `docs/DEPENDENCIES.md`).

## Install on Ubuntu
Tested on **Ubuntu 26.04 LTS (x86_64)**. The prebuilt archive from the [Releases](../../releases) page links against FFmpeg 8 (`libavcodec.so.62`) and SDL3, which are what 26.04 ships; older releases (e.g. 24.04) have neither SDL3 nor FFmpeg 8 packaged, so build from source there against newer libraries.

**Run the prebuilt release**
```sh
sudo apt install libsdl3-0 libavcodec62 libavutil60 zlib1g pipewire pipewire-pulse wireplumber   # runtime
tar xzf singplayer-0.1.0-linux-x86_64.tar.gz && cd singplayer-0.1.0-linux-x86_64
./karaoke-menu --source /dev/sr0        # or --source /path/to/your/owned.iso
```
**Build from source**
```sh
sudo apt install g++ cmake ninja-build pkgconf libsdl3-dev libavcodec-dev libavutil-dev zlib1g-dev
```
Optional: `alsa-utils` (`arecord -l`), `usbutils` (`lsusb`) for diagnostics, `python3-pil python3-numpy` only for developer tooling.

**Things you also need**
- A **Wayland** session for the GUI (SDL3 picks it automatically; the project is developed and tested without X11).
- Your own **original SingStar PS2 disc or ISO**. For a disc in the drive your user needs read access to `/dev/sr0` (on Ubuntu the `cdrom` group or the desktop's ACL for the logged-in user; the app never writes to it and never needs root). Unmount is not required.
- For two-player singing: the original wired **SingStar USB adapter**; it shows up as a 2-channel 48 kHz capture device (blue microphone = channel 0, red = channel 1 on the unit tested). Ordinary USB microphones work as single-player input.
- Audio runs through SDL3 on PipeWire (PulseAudio and ALSA backends also work in principle but were not tested).

## Build (Linux)
Requirements: a C++23 compiler (tested with GCC 15), CMake ≥ 3.20, Ninja, `pkgconf`, zlib, FFmpeg development libraries (`libavcodec`, `libavutil`), SDL3 for the GUI tools. Package names are in the Ubuntu section above.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
tools/regress.sh            # clean rebuild of normal, ASan+UBSan and dev trees
```

## Run
```sh
# Wayland session assumed; pass your own disc or ISO
build/karaoke-menu --source /dev/sr0            # or --source /path/to/owned.iso
build/karaoke --source /dev/sr0 --catalog Pack_EE.PAK 'export\songs_5_0'   # diagnostics, metadata only
build/karaoke-calibrate --source /dev/sr0       # microphone calibration
build/karaoke-mic --list-audio-devices          # per-channel level meter, nothing is recorded
```

## Repository layout
`src/core` portable song/scoring/settings code · `src/media` read-only sources and format parsers · `src/audio` capture, pitch, calibration · `src/script` Lua VM and menu engine · `src/app` SDL3 screens and tools · `tests` synthetic tests · `docs` architecture, compatibility notes and the test report (`docs/COMPATIBILITY.md`, `docs/TEST_REPORT.md`).

## Screenshots
All images are **heavily blurred on purpose**: every frame contains the game's own artwork, fonts, covers or video, so only layout, colours and flow are shown. They come from development captures of the current build (synthetic singer, no real voice) and from two different editions: "sp-*" is the Polish edition ISO, "80s-*" is a different SingStar PS2 disc.

| | | |
|---|---|---|
| ![mode screen, edition sp](docs/screenshots/sp-modes.jpg) | ![song list, edition sp](docs/screenshots/sp-songs.jpg) | ![singing HUD, edition sp](docs/screenshots/sp-hud.jpg) |
| mode screen (sp) | song carousel (sp) | singing HUD: note lanes, sung notes, score bar (sp) |
| ![players, sp](docs/screenshots/sp-players.jpg) | ![difficulty, sp](docs/screenshots/sp-difficulty.jpg) | ![microphone assignment, sp](docs/screenshots/sp-mics.jpg) |
| player count (sp) | difficulty (sp) | microphone assignment, per-channel levels (sp) |
| ![results solo, sp](docs/screenshots/sp-results.jpg) | ![results duet, sp](docs/screenshots/sp-results-duet.jpg) | ![mode screen, edition 80s](docs/screenshots/80s-modes.jpg) |
| results, one player (sp) | results, two players (sp) | mode screen (80s) |
| ![song list, 80s](docs/screenshots/80s-songs.jpg) | ![singing HUD, 80s](docs/screenshots/80s-hud.jpg) | ![microphone assignment, 80s](docs/screenshots/80s-mics.jpg) |
| song carousel (80s) | singing HUD (80s) | microphone assignment (80s) |

The microphone screens show levels measured live from the original wired SingStar USB adapter. The edition shown is chosen by the source you pass; the UI text language follows the disc.

## Project page
A landing page with the blurred screenshots is published with GitHub Pages from the `gh-pages` branch; its source is `site/index.html` (self-contained: no external fonts, scripts or trackers).
