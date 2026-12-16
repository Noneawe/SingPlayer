#include "core/song_catalog.hpp"
#include <cassert>
#include <random>
using namespace kc;
static const char* kDoc = R"(<?xml version="1.0"?>
<!-- comment <SONG ID="1"> -->
<SONG_SET xmlns="x">
  <SONG ID="7" TITLE="A &amp; B &#233;" PERFORMANCE_TYPE='SOLO' PERFORMANCE_NAME="Artist &quot;X&quot;">
    <TEMPO BPM="120.5" RESOLUTION="q"></TEMPO>
    <INFO GENRE="Pop" YEAR="1984"></INFO>
    <VIDEO FRAME_RATE="25" LENGTH="180.25" WIDTH="640"></VIDEO>
    <DUET PLAYER1="a"/>
  </SONG>
  <SONG ID="8" TITLE="No Video"/>
  <SONG ID="x" TITLE="Bad id"></SONG>
</SONG_SET>)";
int main() {
  auto r = parseSongSet(kDoc); assert(r && r->size() == 3);
  auto& s = (*r)[0];
  assert(s.id == 7 && s.title == "A & B \xC3\xA9" && s.artist == "Artist \"X\"" && s.performanceType == "SOLO");
  assert(s.bpm == 120.5 && s.durationSec == 180.25 && s.year == 1984 && s.genre == "Pop" && s.duet);
  assert((*r)[1].id == 8 && (*r)[1].durationSec == 0 && !(*r)[1].duet);
  assert((*r)[2].id == 0);
  assert(!parseSongSet("<SONG_SET><SONG ID=\"1\">"));            // unterminated song
  assert(!parseSongSet("<SONG_SET><SONG ID=1></SONG></SONG_SET>")); // unquoted attribute
  assert(!parseSongSet("<SONG_SET><SONG ID=\"1\" "));            // truncated tag
  assert(!parseSongSet("<other/>"));                             // no root
  assert(!parseSongSet("<SONG_SET><!-- never closed"));
  std::mt19937 rng(3); std::string d = kDoc;
  for (int i = 0; i < 20000; i++) { std::string m = d; for (int k = 0; k < 3; k++) m[rng() % m.size()] = rng(); (void)parseSongSet(m); }
}
