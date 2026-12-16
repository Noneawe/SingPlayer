#pragma once
#include "core/read_only_source.hpp"
#include <string>
#include <string_view>
#include <vector>
namespace kc {
// `export\songlists_N` (SUBSETS document): named song groups, each a list of song ids in display order (e.g. "Carousel", medleys).
// Nested GROUP elements are flattened; only SUBSET Name and its SONG_REF ID values are read. Untrusted input, bounded.
struct SongSubset { std::string name; std::vector<uint32_t> ids; };
std::expected<std::vector<SongSubset>, Err> parseSongSubsets(std::string_view xml);
}
