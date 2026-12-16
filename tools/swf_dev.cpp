// Developer-only (KC_DEV_CAPTURE): render one frame of a disc SWF to a raw RGBA file the developer names, for visual checks. Delete the output after viewing.
// usage: swf-dev <iso|/dev/srN> <entry> <ticks> <out.rgba> [label [w h]]   - prints "w h" and the labels of the movie
#include "media/song_media.hpp"
#include "media/swf_movie.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
using namespace kc;
int main(int argc, char** argv) {
  if (argc < 5) { std::fprintf(stderr, "usage: swf-dev <source> <entry> <ticks> <out.rgba> [label [w h]]\n"); return 2; }
  auto m = SongMedia::open(argv[1], "22376"); if (!m) { std::fprintf(stderr, "open failed\n"); return 1; }
  auto e = (*m)->eeEntry(argv[2], "swf"); if (!e) { std::fprintf(stderr, "entry not found\n"); return 1; }
  auto mv = SwfMovie::load(*e); if (!mv) { std::fprintf(stderr, "swf load failed (%d)\n", int(mv.error())); return 1; }
  std::printf("stage %dx%d fps %.1f labels:", mv->stageWidth(), mv->stageHeight(), mv->frameRate()); for (auto& l : mv->labels()) std::printf(" %s", l.c_str()); std::printf("\n");
  mv->reset(); mv->tick();
  if (argc > 5 && argv[5][0] && !mv->gotoLabel(argv[5], true)) std::fprintf(stderr, "no such label\n");
  for (int i = 0; i < std::atoi(argv[3]); i++) mv->tick();
  const int w = argc > 7 ? std::atoi(argv[6]) : mv->stageWidth(), h = argc > 7 ? std::atoi(argv[7]) : mv->stageHeight();
  auto px = mv->render(w, h); std::printf("frame %d playing %d out %dx%d\n", mv->currentFrame(), mv->playing() ? 1 : 0, w, h);
  std::ofstream(argv[4], std::ios::binary).write(reinterpret_cast<const char*>(px.data()), long(px.size()));
}
