#include "core/song_subsets.hpp"
#include <cassert>
#include <cstring>
using namespace kc;
int main() {
  const char* x = "<SUBSETS><GROUP Name=\"Root\"><SUBSET Name=\"Carousel\"><Name_Legacy>x</Name_Legacy><SONG_REF ID=\"25619\"></SONG_REF><SONG_REF ID=\"7\"></SONG_REF></SUBSET>"
                  "<GROUP Name=\"M\"><SUBSET Name=\"Raj dla nóg\" ID=\"26626\"><SONG_REF ID=\"1\"></SONG_REF></SUBSET></GROUP></GROUP></SUBSETS>";
  auto r = parseSongSubsets(x); assert(r && r->size() == 2);
  assert((*r)[0].name == "Carousel" && (*r)[0].ids.size() == 2 && (*r)[0].ids[0] == 25619 && (*r)[0].ids[1] == 7);
  assert((*r)[1].name == "Raj dla nóg" && (*r)[1].ids.size() == 1);
  assert(parseSongSubsets("")->empty());
  assert(!parseSongSubsets("<SONG_REF ID=\"1\">"));                         // ref outside a subset
  assert(!parseSongSubsets("<SUBSET Name=\"a\"><SONG_REF ID=\"x\">"));      // bad number
  assert(!parseSongSubsets("<SUBSET Name=\"a\"><SONG_REF ID=\"1\""));       // unterminated
  const size_t n = std::strlen(x); for (size_t i = 0; i <= n; i++) (void)parseSongSubsets(std::string_view(x, i));
}
