# karaoke (working title)
Build: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build`
Probe: `./build/karaoke --source /dev/sr0` (read-only, metadata only). See docs/ and CLAUDE.md.
