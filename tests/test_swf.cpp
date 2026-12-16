#include "media/swf.hpp"
#include <cassert>
#include <cstring>
#include <random>
using namespace kc;
using V = std::vector<uint8_t>;
struct BitW { V v; int used = 8; void put(uint32_t x, int n) { for (int i = n - 1; i >= 0; i--) { if (used == 8) { v.push_back(0); used = 0; } v.back() |= ((x >> i) & 1) << (7 - used); used++; } } };
static void le16(V& v, uint32_t x) { v.push_back(uint8_t(x)); v.push_back(uint8_t(x >> 8)); }
static void tag(V& v, uint16_t code, const V& body, bool longForm = false) {
  if (body.size() < 63 && !longForm) le16(v, code << 6 | body.size()); else { le16(v, code << 6 | 63); le16(v, body.size()); le16(v, 0); }
  v.insert(v.end(), body.begin(), body.end());
}
static V rect(int nb, int32_t a, int32_t b, int32_t c, int32_t d) { BitW w; w.put(nb, 5); for (int32_t x : {a, b, c, d}) w.put(uint32_t(x) & ((1u << nb) - 1), nb); return w.v; }
static V swf(const V& tags, uint8_t sig = 'F') {
  V v = {sig, 'W', 'S', 4, 0, 0, 0, 0}; auto r = rect(15, 0, 12800, 0, 10240); v.insert(v.end(), r.begin(), r.end()); le16(v, 50 * 256); le16(v, 3);
  v.insert(v.end(), tags.begin(), tags.end()); uint32_t n = v.size(); for (int i = 0; i < 4; i++) v[4 + i] = uint8_t(n >> (8 * i)); return v;
}
int main() {
  V t; tag(t, 9, {1, 2, 3}); tag(t, 12, {0x07, 0x00}); tag(t, 1, {}); tag(t, 43, V{'A', 'b', 0}); tag(t, 12, V(100, 0xAA), true);   // long form with a 100-byte body
  V sprite = {1, 0, 2, 0}; tag(sprite, 1, {}); tag(sprite, 0, {}); tag(t, 39, sprite); tag(t, 0, {});
  auto s = swf(t); auto i = parseSwfBytes(s.data(), s.size());
  assert(i && i->version == 4 && i->xMax == 12800 && i->yMax == 10240 && i->frameRate == 50.0 && i->frameCount == 3);
  assert(i->tags.size() == 9 && i->tags[0].code == 9 && i->tags[0].length == 3 && i->tags[4].length == 100 && i->tags[5].code == 39 && i->tags[6].depth == 1 && i->tags[7].depth == 1 && i->tags[8].depth == 0 && i->tags[8].code == 0);
  assert(std::string(swfTagName(26)) == "PlaceObject2" && std::string(swfTagName(999)) == "?");
  { V c = s; c[0] = 'C'; assert(parseSwfBytes(c.data(), c.size()).error() == Err::Unsupported); }
  { V c = s; c[1] = 'X'; assert(!parseSwfBytes(c.data(), c.size())); }
  { V c = s; c.resize(c.size() - 3); assert(!parseSwfBytes(c.data(), c.size())); }                       // file length > data
  { V bad; tag(bad, 12, V(10, 0)); bad.resize(bad.size() - 4); auto b = swf(bad); b.resize(b.size()); assert(!parseSwfBytes(b.data(), b.size())); }  // tag body past end
  { V sp = {1, 0, 1, 0}; tag(sp, 1, {}); V u; tag(u, 39, sp); auto b = swf(u); assert(!parseSwfBytes(b.data(), b.size())); }     // sprite without End
  { V sp = {1, 0, 1, 0}; V u; for (int k = 0; k < 12; k++) { V w = sp; tag(w, 0, {}); (void)w; } // nesting depth limit
    V inner = {1, 0, 1, 0}; tag(inner, 0, {}); for (int k = 0; k < 10; k++) { V outer = {1, 0, 1, 0}; tag(outer, 39, inner); tag(outer, 0, {}); inner = outer; } tag(u, 39, inner); auto b = swf(u); assert(!parseSwfBytes(b.data(), b.size())); }
  assert(!parseSwfBytes(s.data(), 5));
  // actions
  { V a = {0x06, 0x81, 2, 0, 5, 0, 0x07, 0x00}; auto r = parseSwfActions(a.data(), a.size()); assert(r && r->size() == 3 && (*r)[1].op == 0x81 && (*r)[1].length == 2 && (*r)[1].offset == 4);
    V cut = {0x81, 9, 0, 1}; assert(!parseSwfActions(cut.data(), cut.size())); V open = {0x07}; assert(parseSwfActions(open.data(), 1)->size() == 1); }
  // shape styles (DefineShape2): id, rect, 2 fills (solid red, bitmap fill id 7 with identity-ish matrix), 1 line style, then edges
  { V b; le16(b, 5); auto r = rect(10, 0, 100, 0, 100); b.insert(b.end(), r.begin(), r.end()); b.push_back(2);
    b.push_back(0x00); b.push_back(255); b.push_back(0); b.push_back(0);
    b.push_back(0x41); le16(b, 7); BitW m; m.put(1, 1); m.put(5, 5); m.put(0x100, 5 * 2 > 0 ? 5 : 5); m.put(0x100, 5); m.put(0, 1); m.put(0, 5); m.put(0, 5 * 0 + 0); b.insert(b.end(), m.v.begin(), m.v.end());
    b.push_back(1); le16(b, 20); b.push_back(1); b.push_back(2); b.push_back(3); b.push_back(0x00);
    auto st = parseSwfShapeStyles(b.data(), b.size(), 22);
    assert(st && st->shapeId == 5 && st->fills.size() == 2 && st->fills[0].rgba == 0xFF0000FFu && st->fills[1].type == 0x41 && st->fills[1].bitmapId == 7 && st->lineStyles == 1 && st->edgesOffset <= b.size());
    assert(!parseSwfShapeStyles(b.data(), b.size() / 2, 22)); assert(parseSwfShapeStyles(b.data(), b.size(), 4).error() == Err::Unsupported);
    V odd = b; odd[2 + r.size() + 1] = 0x30; assert(parseSwfShapeStyles(odd.data(), odd.size(), 22).error() == Err::Unsupported); }   // unknown fill type
  std::mt19937 g(11); for (int k = 0; k < 20000; k++) { V c = s; for (int j = 0; j < 4; j++) c[g() % c.size()] = uint8_t(g()); (void)parseSwfBytes(c.data(), c.size()); V a(12); for (auto& x : a) x = uint8_t(g()); (void)parseSwfActions(a.data(), a.size()); (void)parseSwfShapeStyles(a.data(), a.size(), 22); }
}
