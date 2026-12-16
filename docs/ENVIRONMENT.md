# M0 environment (observed 2026-12-15)
- x86_64, kernel 7.0.0-43-generic, Ubuntu; cmake 4.2.3, ninja 1.13.2, g++ 15.2.0 (C++23 needed for std::expected).
- Audio: PipeWire 1.6.2 + WirePlumber; ALSA 1.2.15.3 dev present. Only Dummy Output sink currently.
- Dev libs present: wayland-client 1.24, xkbcommon, libdecor, EGL/GLES3, SDL2 2.32.10, libpipewire-0.3, libudev, wayland-scanner.
- Missing: SDL3, FFmpeg dev (libav*), sqlite3, Vulkan. ffprobe binary exists. Nothing installed without user approval.
- Session: remote shell; a Wayland compositor (GNOME/Mutter) is available on the machine.
  Decision: the GUI is Wayland-only (no X11). Run with `env -u DISPLAY SDL_VIDEODRIVER=wayland` (set `WAYLAND_DISPLAY`/`XDG_RUNTIME_DIR` if the session does not export them).
- Optical: /dev/sr0 (group cdrom, ACL grants access to the logged-in user), UDF, 4000546816 bytes, label SINGSTAR_SP_POL, auto-mounted read-only by udisks.
- Disc top level (names/sizes only, nothing read or copied): system.cnf (BOOT2 = SCES_550.61, PAL), sces_550.61, Pack_EE.PAK (34 MB), Pak_IOP0.PAK (3.8 GB), Pak_IOPM.PAK (114 MB), iop/ (IRX modules incl. usbmic.irx, singstrm.irx, singsnd.irx, pak.irx).
  Candidate formats: PAK archives (unverified internals); streaming codec unknown. No codec claimed yet.
- Microphone: Sony SingStar USBMIC, USB 1415:0000, one device ALSA card 1, capture S16_LE, 8–48 kHz, altset1 mono, altset2 stereo (FL FR). One adapter seen; red/blue mapping NOT yet verified.
- Codex plugin: openai-codex/codex 1.0.6 (Apache-2.0), agent codex:codex-rescue, commands adversarial-review, cancel, rescue, result, review, setup, status, transfer. codex-cli 0.177.4. `/codex:setup` run 2026-12-15: ready, node 22.22.1, npm 9.2.0, ChatGPT login verified, review gate off, shared runtime starts on first job.
- Skills present: ponytail, caveman, cavecrew, others unrelated.
