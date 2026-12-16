#include "media/swf.hpp"
namespace kc {
const char* swfTagName(uint16_t c) {
  switch (c) {
    case 0: return "End"; case 1: return "ShowFrame"; case 2: return "DefineShape"; case 4: return "PlaceObject"; case 5: return "RemoveObject";
    case 6: return "DefineBits"; case 7: return "DefineButton"; case 8: return "JPEGTables"; case 9: return "SetBackgroundColor"; case 10: return "DefineFont";
    case 11: return "DefineText"; case 12: return "DoAction"; case 13: return "DefineFontInfo"; case 14: return "DefineSound"; case 15: return "StartSound";
    case 17: return "DefineButtonSound"; case 18: return "SoundStreamHead"; case 19: return "SoundStreamBlock"; case 20: return "DefineBitsLossless";
    case 21: return "DefineBitsJPEG2"; case 22: return "DefineShape2"; case 23: return "DefineButtonCxform"; case 24: return "Protect";
    case 26: return "PlaceObject2"; case 28: return "RemoveObject2"; case 32: return "DefineShape3"; case 33: return "DefineText2"; case 34: return "DefineButton2";
    case 35: return "DefineBitsJPEG3"; case 36: return "DefineBitsLossless2"; case 37: return "DefineEditText"; case 39: return "DefineSprite";
    case 43: return "FrameLabel"; case 45: return "SoundStreamHead2"; case 46: return "DefineMorphShape"; case 48: return "DefineFont2";
    case 56: return "ExportAssets"; case 57: return "ImportAssets"; case 58: return "EnableDebugger"; case 59: return "DoInitAction"; case 60: return "DefineVideoStream";
    default: return "?";
  }
}
namespace {
struct Bits {
  const uint8_t* p; size_t n; size_t bit = 0; bool bad = false;
  uint32_t get(int k) { uint32_t v = 0; for (int i = 0; i < k; i++) { if (bit / 8 >= n) { bad = true; return 0; } v = v << 1 | ((p[bit / 8] >> (7 - bit % 8)) & 1); bit++; } return v; }
  int32_t sget(int k) { uint32_t v = get(k); return k && (v >> (k - 1)) ? int32_t(v | ~0u << k) : int32_t(v); }
};
// Tags from [off, end); stops after End (0). Returns false on a malformed list.
bool tagList(const uint8_t* p, size_t off, size_t end, int depth, SwfInfo& info) {
  if (depth > 8) return false;
  while (off + 2 <= end) {
    const uint16_t h = p[off] | p[off + 1] << 8; off += 2;
    const uint16_t code = h >> 6; uint64_t len = h & 63;
    if (len == 63) { if (off + 4 > end) return false; len = p[off] | p[off + 1] << 8 | p[off + 2] << 16 | uint32_t(p[off + 3]) << 24; off += 4; }
    if (off + len > end) return false;
    if (info.tags.size() >= 200000) return false;
    info.tags.push_back({code, uint32_t(off), uint32_t(len), uint8_t(depth)});
    if (code == 39) { if (len < 4 || !tagList(p, off + 4, off + len, depth + 1, info)) return false; }   // sprite id, frame count, then tags
    off += len;
    if (code == 0) return true;
  }
  return depth == 0 ? true : false;   // top level may end without End; a sprite must have it
}
}
std::expected<SwfInfo, Err> parseSwfBytes(const uint8_t* p, size_t n) {
  if (n < 12) return std::unexpected(Err::Format);
  if (p[1] != 'W' || p[2] != 'S' || (p[0] != 'F' && p[0] != 'C')) return std::unexpected(Err::Format);
  if (p[0] == 'C') return std::unexpected(Err::Unsupported);
  SwfInfo i; i.version = p[3]; i.fileLength = p[4] | p[5] << 8 | p[6] << 16 | uint32_t(p[7]) << 24;
  if (i.fileLength < 12 || i.fileLength > n) return std::unexpected(Err::Format);
  Bits b{p + 8, i.fileLength - 8};
  const int nb = int(b.get(5)); i.xMin = b.sget(nb); i.xMax = b.sget(nb); i.yMin = b.sget(nb); i.yMax = b.sget(nb);
  if (b.bad) return std::unexpected(Err::Format);
  size_t off = 8 + (5 + 4 * nb + 7) / 8;
  if (off + 4 > i.fileLength) return std::unexpected(Err::Format);
  i.frameRate = (p[off] | p[off + 1] << 8) / 256.0; i.frameCount = uint16_t(p[off + 2] | p[off + 3] << 8); off += 4;
  if (!tagList(p, off, i.fileLength, 0, i)) return std::unexpected(Err::Format);
  return i;
}
namespace {
// Bounds-checked reader for shape headers: byte and bit access, all reads past the end set `bad`.
struct Rd {
  const uint8_t* p; size_t n; size_t pos = 0; bool bad = false;
  uint32_t u8() { if (pos + 1 > n) { bad = true; return 0; } return p[pos++]; }
  uint32_t u16() { uint32_t a = u8(); return a | u8() << 8; }
  void skip(size_t k) { if (pos + k > n) { bad = true; pos = n; } else pos += k; }
  uint32_t bits(size_t& bit, int k) { uint32_t v = 0; for (int i = 0; i < k; i++, bit++) { if (bit / 8 >= n) { bad = true; return 0; } v = v << 1 | ((p[bit / 8] >> (7 - bit % 8)) & 1); } return v; }
  void rect() { size_t bit = pos * 8; const int nb = int(bits(bit, 5)); bits(bit, 4 * nb); pos = (bit + 7) / 8; }
  void matrix() {
    size_t bit = pos * 8;
    if (bits(bit, 1)) { const int k = int(bits(bit, 5)); bits(bit, 2 * k); }       // scale
    if (bits(bit, 1)) { const int k = int(bits(bit, 5)); bits(bit, 2 * k); }       // rotate/skew
    const int k = int(bits(bit, 5)); bits(bit, 2 * k);                              // translate
    pos = (bit + 7) / 8;
  }
};
}
std::expected<SwfShapeStyles, Err> parseSwfShapeStyles(const uint8_t* body, size_t n, uint16_t code) {
  if (code != 2 && code != 22 && code != 32) return std::unexpected(Err::Unsupported);
  Rd r{body, n}; SwfShapeStyles o; o.shapeId = uint16_t(r.u16()); r.rect();
  const bool alpha = code == 32, wide = code != 2;
  size_t nf = r.u8(); if (nf == 0xFF && wide) nf = r.u16();
  for (size_t k = 0; k < nf && !r.bad; k++) {
    SwfFill f{uint8_t(r.u8()), 0, 0};
    if (f.type == 0x00) { f.rgba = r.u8() | r.u8() << 8 | r.u8() << 16; f.rgba |= alpha ? r.u8() << 24 : 0xFFu << 24; }
    else if (f.type >= 0x40 && f.type <= 0x43) { f.bitmapId = uint16_t(r.u16()); r.matrix(); }
    else if (f.type == 0x10 || f.type == 0x12) { r.matrix(); const size_t stops = r.u8() & 15; r.skip(stops * (alpha ? 5 : 4)); }
    else return std::unexpected(Err::Unsupported);
    if (o.fills.size() >= 4096) return std::unexpected(Err::Format);
    o.fills.push_back(f);
  }
  size_t nl = r.u8(); if (nl == 0xFF && wide) nl = r.u16();
  for (size_t k = 0; k < nl && !r.bad; k++) { r.u16(); r.skip(alpha ? 4 : 3); }   // width, colour
  if (r.bad) return std::unexpected(Err::Format);
  o.lineStyles = nl; o.edgesOffset = r.pos; return o;
}
std::expected<std::vector<SwfAction>, Err> parseSwfActions(const uint8_t* b, size_t n) {
  std::vector<SwfAction> out; size_t i = 0;
  while (i < n) {
    const uint8_t op = b[i++]; if (op == 0) return out;
    uint32_t len = 0;
    if (op >= 0x80) { if (i + 2 > n) return std::unexpected(Err::Format); len = b[i] | b[i + 1] << 8; i += 2; if (i + len > n) return std::unexpected(Err::Format); }
    if (out.size() >= 100000) return std::unexpected(Err::Format);
    out.push_back({op, uint32_t(i), len}); i += len;
  }
  return out;   // a body without the terminating 0 is accepted
}
std::expected<SwfInfo, Err> parseSwf(const IReadOnlySource& s) {
  constexpr uint64_t kMax = 16u << 20; const uint64_t sz = s.size();
  if (sz > kMax) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(sz); auto r = s.readAt(0, b.data(), b.size());
  if (!r) return std::unexpected(r.error());
  if (*r != sz) return std::unexpected(Err::Io);
  return parseSwfBytes(b.data(), b.size());
}
}
