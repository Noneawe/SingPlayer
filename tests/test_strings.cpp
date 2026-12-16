#include "media/strings.hpp"
#include <cstring>
#include <cassert>
#include <random>
using namespace kc;
static std::vector<uint8_t> u16(const std::u16string& s) { std::vector<uint8_t> v; for (char16_t c : s) { v.push_back(uint8_t(c)); v.push_back(uint8_t(c >> 8)); } return v; }
static std::expected<StringTable, Err> P(const std::u16string& s) { auto v = u16(s); return parseStringsBytes(v.data(), v.size()); }
int main() {
  auto t = P(u"ab\nŚwę\r\n\nó"); assert(t && t->lines.size() == 4);
  assert(t->lines[0] == "ab" && t->lines[1] == "\xC5\x9A" "w\xC4\x99" && t->lines[2].empty() && t->lines[3] == "\xC3\xB3");     // CR dropped, last line without LF kept
  assert(P(u"x\n")->lines.size() == 1 && P(u"")->lines.empty() && P(u"\n")->lines.size() == 1);
  { auto s = P(u"\xFEFF" "a\n"); assert(s && s->lines.size() == 1 && s->lines[0] == "a"); }                                      // BOM skipped
  { auto s = P(std::u16string{u'\xD83D', u'\xDE00', u'\n'}); assert(s && s->lines[0] == "\xF0\x9F\x98\x80"); }                    // surrogate pair -> U+1F600
  { auto s = P(std::u16string{u'a', u'\xD800', u'b', u'\xDC00', u'\n'}); assert(s && s->lines[0] == "a\xEF\xBF\xBD" "b\xEF\xBF\xBD"); }   // lone surrogates -> U+FFFD
  { std::vector<uint8_t> odd(5, 'a'); assert(!parseStringsBytes(odd.data(), odd.size())); }
  { std::u16string big(100001, u'\n'); assert(!P(big)); }                                                                          // line limit
  const char* ids = "-- header\r\n\r\nNO_TEXT = 0\r\nSING_POP = 1\nbad line\nX = \nY = 12a\nSING_POP = 7\n  SPACED   =   3  \n- Z = 9\nLAST = 4";
  auto d = parseStringIdsBytes(reinterpret_cast<const uint8_t*>(ids), std::strlen(ids)); assert(d && d->items.size() == 5);
  assert(*d->find("SING_POP") == 1 && *d->find("SPACED") == 3 && *d->find("LAST") == 4 && !d->find("Y") && !d->find("Z"));          // first name wins; junk ignored
  { auto tb = P(u"zero\none\ntwo\n\n"); const char* i2 = "A = 0\nB = 1\nC = 2\n"; auto id = parseStringIdsBytes(reinterpret_cast<const uint8_t*>(i2), std::strlen(i2));
    assert(tb->lines.size() == 4 && *tb->byId(*id, "B") == "one" && !tb->byId(*id, "Q"));
    auto shifted = P(u"zero\none\ntwo\nextra\n\n"); assert(!shifted->byId(*id, "C")); }                                      // embedded newline: ambiguous -> nullptr
  std::mt19937 g(3); std::vector<uint8_t> base = u16(u"abc\ndą\n\nxyz"); const char* b2 = "A = 1\nB = 2\n";
  for (int i = 0; i < 20000; i++) { auto v = base; for (int k = 0; k < 3; k++) v[g() % v.size()] = uint8_t(g()); (void)parseStringsBytes(v.data(), v.size());
    std::string s(b2); for (int k = 0; k < 2; k++) s[g() % s.size()] = char(g()); (void)parseStringIdsBytes(reinterpret_cast<const uint8_t*>(s.data()), s.size()); }
}
