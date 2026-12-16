#pragma once
#include "core/read_only_source.hpp"
#include <string_view>
#include <vector>
namespace kc {
// Minimal catalog metadata only (title, artist, duration...). Lyrics and note charts are never parsed here.
struct SongInfo {
  uint32_t id = 0;
  std::string title, artist, performanceType, genre;
  double durationSec = 0, bpm = 0;
  int year = 0;
  bool duet = false;
};
// Scans a SONG_SET document. Not a general XML parser: handles start/end tags, attributes, entities,
// comments/CDATA skipping. Input is untrusted; every length is bounded.
std::expected<std::vector<SongInfo>, Err> parseSongSet(std::string_view xml);
}
