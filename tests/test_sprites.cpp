#include "media/sprites.hpp"
#include <cassert>
#include <cstring>
using namespace kc;
static auto P(const char* s) { return parseSpritesBytes(s, std::strlen(s)); }
int main() {
  auto r = P("<TPAGE_SET>\n\t<TPAGE_BIT NAME=\"menu_HeartIcon\" TEXTURE=\"newmenu02\" OX=\"1\" OY=\"-2\" U=\"0\" V=\"161\" WIDTH=\"37\" HEIGHT=\"42\"></TPAGE_BIT>\n"
             "\t<TPAGE_BIT NAME=\"Old\" INDEX=\"0\" ID=\"1\" TPAGE=\"18\" U=\"6\" V=\"12\" WIDTH=\"20\" HEIGHT=\"23\"></TPAGE_BIT>\n</TPAGE_SET>");
  assert(r && r->size() == 1);
  const Sprite& s = (*r)[0]; assert(s.name == "menu_HeartIcon" && s.texture == "newmenu02" && s.ox == 1 && s.oy == -2 && s.u == 0 && s.v == 161 && s.w == 37 && s.h == 42);
  assert(P("")->empty());
  assert(!P("<TPAGE_BIT NAME=\"a\" TEXTURE=\"b\" U=\"x\" V=\"0\" WIDTH=\"1\" HEIGHT=\"1\">"));      // bad number
  assert(P("<TPAGE_BIT NAME=\"a\" TEXTURE=\"b\" U=\"0\" V=\"0\" WIDTH=\"0\" HEIGHT=\"1\">")->empty());   // placeholder, skipped
  assert(!P("<TPAGE_BIT NAME=\"a\" TEXTURE=\"b\" U=\"0\" V=\"0\" WIDTH=\"-1\" HEIGHT=\"1\">"));        // negative size
  assert(!P("<TPAGE_BIT NAME=\"a\" TEXTURE=\"b\" U=\"0\" V=\"0\" WIDTH=\"1\" HEIGHT=\"1\""));       // unterminated
  assert(P("<TPAGE_BIT NAME=\"a\" TEXTURE=\"b\" U=\"-3\" V=\"0\" WIDTH=\"1\" HEIGHT=\"1\">").error() == Err::Format);   // negative origin
  const char* trunc = "<TPAGE_BIT NAME=\"a\" TEXTURE=\"b\" U=\"1\" V=\"1\" WIDTH=\"2\" HEIGHT=\"2\">"; for (size_t n = 0; n <= std::strlen(trunc); n++) (void)parseSpritesBytes(trunc, n);
  auto c = parseColoursBytes("<COLOUR_SET>\n<COLOUR NAME=\"Background\" RED=\"242\" GREEN=\"1\" BLUE=\"2\" ALPHA=\"255\"></COLOUR></COLOUR_SET>", 95);
  assert(c && c->size() == 1 && c->at("Background") == (242u | 1u << 8 | 2u << 16 | 255u << 24));
  const char* bad = "<COLOUR NAME=\"x\" RED=\"300\" GREEN=\"1\" BLUE=\"2\">"; assert(!parseColoursBytes(bad, std::strlen(bad)));
}
