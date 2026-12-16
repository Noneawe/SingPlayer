// Developer-only (KC_DEV_CAPTURE): decode one disc TX2 texture to a raw RGBA file the developer names, for visual checks. Delete the output after viewing.
// usage: tex-dev <iso|/dev/srN> <entry without extension> <out.rgba>   - prints "w h"
#include "media/song_media.hpp"
#include "media/tx2.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
using namespace kc;
int main(int argc, char** argv) {
  if (argc != 4) { std::fprintf(stderr, "usage: tex-dev <source> <entry> <out.rgba>\n"); return 2; }
  auto m = SongMedia::open(argv[1], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376"); if (!m) return 1;
  auto e = (*m)->eeEntry(argv[2], "tx2"); if (!e) { std::fprintf(stderr, "entry not found\n"); return 1; }
  if (std::string(argv[3]).ends_with(".stored")) {   // dev: stored pixel block (0x100 .. +pixBytes) for layout experiments
    std::vector<uint8_t> b(e->size()); (void)e->readAt(0, b.data(), b.size()); const uint32_t n = uint32_t(b[64]) | b[65] << 8 | b[66] << 16 | uint32_t(b[67]) << 24;
    if (0x100 + size_t(n) > b.size()) return 1;
    std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char*>(&b[0x100]), n);
    return 0; }
  if (std::string(argv[3]) == "-raw") {   // console only: header words and the non-zero 32-bit words after the pixel block
    std::vector<uint8_t> b(e->size()); (void)e->readAt(0, b.data(), b.size()); auto w = [&](size_t o) { return uint32_t(b[o]) | b[o + 1] << 8 | b[o + 2] << 16 | uint32_t(b[o + 3]) << 24; };
    std::printf("size %zu header:", b.size()); for (size_t o = 0; o < 0x100; o += 4) if (w(o)) std::printf(" [%zx]=%x", o, w(o));
    std::printf("\ntail words after 0x1000+0x100:"); int n = 0; for (size_t o = 0x100 + w(64); o + 4 <= b.size() && n < 60; o += 4) if (w(o)) { std::printf(" [%zx]=%x", o, w(o)); n++; }
    std::printf("\n"); return 0; }
  auto t = parseTx2(*e); if (!t) { std::fprintf(stderr, "decode failed (%d)\n", int(t.error())); return 1; }
  if (std::string(argv[3]) == "-") {   // console statistics only: index histogram + first palette entries
    int h[256] = {}; for (auto v : t->index) h[v]++; std::printf("%ux%u bpp %d\nindex histogram:", t->width, t->height, t->bpp); for (int i = 0; i < 256; i++) if (h[i]) std::printf(" %d:%d", i, h[i]);
    std::printf("\npalette:"); for (int i = 0; i < (t->bpp == 4 ? 16 : 256); i++) if (h[i]) std::printf(" %d=%08x", i, t->palette[i]); std::printf("\n"); return 0; }
  auto px = t->rgba(); std::printf("%d %d\n", t->width, t->height);
  std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char*>(px.data()), long(px.size()));
}
