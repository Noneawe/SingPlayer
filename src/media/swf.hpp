#pragma once
#include "core/read_only_source.hpp"
#include <vector>
namespace kc {
// Structure of a Flash (SWF) movie: header and the tag list, no rendering. The disc's menu movies are "FWS" version 4 (uncompressed).
// Compressed "CWS" files give Err::Unsupported (no zlib here yet). DefineSprite (39) bodies are parsed recursively (depth 1..8).
struct SwfTag { uint16_t code; uint32_t offset, length; uint8_t depth; };   // offset/length = tag body inside the file
struct SwfInfo {
  uint8_t version = 0; uint32_t fileLength = 0;
  int32_t xMin = 0, xMax = 0, yMin = 0, yMax = 0;      // twips (1/20 px)
  double frameRate = 0; uint16_t frameCount = 0;
  std::vector<SwfTag> tags;
};
std::expected<SwfInfo, Err> parseSwf(const IReadOnlySource& s);
std::expected<SwfInfo, Err> parseSwfBytes(const uint8_t* p, size_t n);
// Flash 4 action records inside a DoAction body: opcode, and for opcodes >= 0x80 a u16 length + data. Ends at opcode 0.
struct SwfAction { uint8_t op; uint32_t offset, length; };   // offset/length = data bytes inside the buffer given to the parser
std::expected<std::vector<SwfAction>, Err> parseSwfActions(const uint8_t* body, size_t n);
// Style tables of DefineShape (2), DefineShape2 (22) and DefineShape3 (32). Edge records after them are not decoded yet.
struct SwfFill { uint8_t type; uint32_t rgba; uint16_t bitmapId; };   // type 0 solid (rgba, r in the low byte), 0x10/0x12 gradient, 0x40..0x43 bitmap (bitmapId)
struct SwfShapeStyles { uint16_t shapeId = 0; std::vector<SwfFill> fills; size_t lineStyles = 0; size_t edgesOffset = 0; };   // edgesOffset: byte after the style tables
std::expected<SwfShapeStyles, Err> parseSwfShapeStyles(const uint8_t* body, size_t n, uint16_t tagCode);
const char* swfTagName(uint16_t code);                 // "?" for unknown codes
}
