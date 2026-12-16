#pragma once
#include "core/read_only_source.hpp"
#include <vector>
namespace kc {
// The disc's ".tga" entries (export\london, scee, title, textures\page_0..9) are standard uncompressed Targa, true colour,
// 24 or 32 bits, optionally followed by a TGA 2.0 footer. Output is top-down RGBA8. The alpha range used by the game
// (GS-style 0x80 = opaque?) was not checked, so alpha is returned unscaled. Other image types: Err::Unsupported.
struct TgaImage { uint32_t width = 0, height = 0; std::vector<uint8_t> rgba; };
std::expected<TgaImage, Err> parseTga(const IReadOnlySource& s);
}
