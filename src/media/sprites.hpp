#pragma once
#include "core/read_only_source.hpp"
#include <map>
#include <string>
#include <vector>
namespace kc {
// Named sprite rectangles of `textures\textures` (xml): <TPAGE_BIT NAME=".." TEXTURE=".." OX OY U V WIDTH HEIGHT>. TEXTURE names a file in
// `textures\menuitem` (tx2). Older page-numbered entries without TEXTURE are skipped. RAM only.
struct Sprite { std::string name, texture; int ox = 0, oy = 0, u = 0, v = 0, w = 0, h = 0; };
std::expected<std::vector<Sprite>, Err> parseSprites(const IReadOnlySource& s);
std::expected<std::vector<Sprite>, Err> parseSpritesBytes(const char* p, size_t n);
// `<COLOUR NAME=".." RED GREEN BLUE ALPHA>` sets (menustyle\colours, colours): name -> r | g<<8 | b<<16 | a<<24.
std::expected<std::map<std::string, uint32_t>, Err> parseColoursBytes(const char* p, size_t n);
std::expected<std::map<std::string, uint32_t>, Err> parseColours(const IReadOnlySource& s);
}
