#include "media/swf_movie.hpp"
#include <cassert>
#include <cstring>
using namespace kc;
using B = std::vector<uint8_t>;
struct Bits { B v; int n = 0;
  void put(uint32_t x, int k) { for (int i = k - 1; i >= 0; i--) { if (n % 8 == 0) v.push_back(0); if ((x >> i) & 1) v.back() |= uint8_t(0x80 >> (n % 8)); n++; } } };
static void le16(B& b, uint32_t x) { b.push_back(uint8_t(x)); b.push_back(uint8_t(x >> 8)); }
static void tag(B& f, int code, const B& body) { le16(f, uint32_t(code << 6 | 63)); le16(f, uint32_t(body.size())); le16(f, 0); f.insert(f.end(), body.begin(), body.end()); }
static B rect(int w, int h) { Bits b; b.put(15, 5); b.put(0, 15); b.put(uint32_t(w * 20), 15); b.put(0, 15); b.put(uint32_t(h * 20), 15); return b.v; }
static B swf(const B& tags) { B f = {'F', 'W', 'S', 4, 0, 0, 0, 0}; B r = rect(100, 100); f.insert(f.end(), r.begin(), r.end()); le16(f, 50 << 8); le16(f, 4); f.insert(f.end(), tags.begin(), tags.end()); const uint32_t n = uint32_t(f.size()); f[4] = uint8_t(n); f[5] = uint8_t(n >> 8); return f; }
static B square(uint16_t id, int r, int g, int b) {   // clockwise square (200,200)-(1000,1000) twips, fill style 1 on the right
  B body; le16(body, id); B rc = rect(100, 100); body.insert(body.end(), rc.begin(), rc.end());
  body.push_back(1); body.push_back(0); body.push_back(uint8_t(r)); body.push_back(uint8_t(g)); body.push_back(uint8_t(b)); body.push_back(0);
  Bits s; s.put(1, 4); s.put(0, 4);
  s.put(0, 1); s.put(5, 5); s.put(11, 5); s.put(200, 11); s.put(200, 11); s.put(1, 1);
  auto line = [&](int dx, int dy) { s.put(1, 1); s.put(1, 1); s.put(9, 4); s.put(1, 1); s.put(uint32_t(dx) & 2047, 11); s.put(uint32_t(dy) & 2047, 11); };
  line(800, 0); line(0, 800); line(-800, 0); line(0, -800);
  s.put(0, 1); s.put(0, 5);
  body.insert(body.end(), s.v.begin(), s.v.end()); return body;
}
static B place(uint16_t depth, uint16_t id) { B b; b.push_back(6); le16(b, depth); le16(b, id); b.push_back(0); return b; }   // flags: char + matrix; matrix bits all zero
static B label(const char* s) { B b(s, s + std::strlen(s)); b.push_back(0); return b; }
int main() {
  B t; tag(t, 9, {255, 255, 255}); tag(t, 2, square(1, 255, 0, 0)); tag(t, 26, place(1, 1)); tag(t, 1, {}); tag(t, 12, {0x07, 0}); tag(t, 1, {}); tag(t, 43, label("Second")); tag(t, 1, {}); tag(t, 0, {});
  auto m = SwfMovie::load(swf(t).data(), swf(t).size()); assert(m);
  assert(m->stageWidth() == 100 && m->stageHeight() == 100);
  m->tick();
  auto px = m->render(100, 100);
  auto at = [&](int x, int y, int c) { return px[(size_t(y) * 100 + size_t(x)) * 4 + size_t(c)]; };
  assert(at(30, 30, 0) == 255 && at(30, 30, 1) == 0 && at(30, 30, 2) == 0);   // inside the square: red
  assert(at(5, 5, 0) == 255 && at(5, 5, 1) == 255);                            // outside: white background
  assert(at(9, 30, 1) == 255 && at(11, 30, 1) == 0);                           // edge at x = 10 px
  auto half = m->render(50, 50); assert(half[(15 * 50 + 15) * 4 + 1] == 0 && half[(2 * 50 + 2) * 4 + 1] == 255);   // scaling
  auto clear = m->render(100, 100, true); assert(clear[3] == 0 && clear[(30 * 100 + 30) * 4 + 3] == 255);
  assert(m->labels().size() == 1 && m->labels()[0] == "Second");
  m->tick(); assert(m->currentFrame() == 1 && !m->playing());   // Stop in frame 1
  m->tick(); assert(m->currentFrame() == 1);                      // stays
  assert(m->gotoLabel("Second", true) && m->currentFrame() == 2 && !m->gotoLabel("Nope", true));
  // malformed input must not crash: truncations of a valid file
  const B good = swf(t);
  for (size_t n = 0; n < good.size(); n++) { auto r = SwfMovie::load(good.data(), n); if (r) { r->tick(); (void)r->render(20, 20); } }
  B bad = good; for (size_t i = 12; i < bad.size(); i += 3) { B c = bad; c[i] ^= 0xFF; auto r = SwfMovie::load(c.data(), c.size()); if (r) { r->tick(); r->tick(); (void)r->render(20, 20); } }
  B comp = good; comp[0] = 'C'; assert(!SwfMovie::load(comp.data(), comp.size()));
}
