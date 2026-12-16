#include "core/melody.hpp"
#include "core/xml_lite.hpp"
#include <cassert>
#include <random>
using namespace kc;
static const char* kDoc = "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>\n"
  "<MELODY Version=\"1\" Tempo=\"120.0\" Resolution=\"Demisemiquaver\">\n<!-- <NOTE MidiNote=\"1\" Duration=\"1\"> -->\n"
  "  <SENTENCE Singer=\"Solo 1\">\n"
  "    <NOTE MidiNote=\"0\" Duration=\"8\" Lyric=\"\"></NOTE>\n"
  "    <NOTE MidiNote=\"60\" Duration=\"4\" Lyric=\"Z\xF3\xB3w \"></NOTE>\n"
  "    <NOTE MidiNote=\"62\" Duration=\"4\" Lyric=\"a &amp; b\" Bonus=\"Yes\"><ADRS Id=\"0\"></ADRS></NOTE>\n"
  "  </SENTENCE>\n  <SENTENCE>\n"
  "    <NOTE MidiNote=\"58\" Duration=\"2\" Lyric=\"x\" Rap=\"Yes\"/>\n"
  "    <NOTE MidiNote=\"60\" Duration=\"2\" Lyric=\"y\" FreeStyle=\"Yes\"></NOTE>\n"
  "  </SENTENCE>\n</MELODY>";
int main() {
  auto r = parseMelody(kDoc); assert(r);
  assert(r->bpm == 120 && std::abs(r->tickSec - 60.0 / 120 / 8) < 1e-12 && r->totalTicks == 8 + 4 + 4 + 2 + 2 && r->sentences.size() == 2);
  auto& s = r->sentences;
  assert(s[0].singer == "Solo 1" && s[0].notes.size() == 3 && s[1].notes.size() == 2);
  assert(s[0].notes[0].kind == NoteKind::Rest && s[0].notes[0].startTick == 0);
  assert(s[0].notes[1].lyric == "Z\xC3\xB3\xC2\xB3w ");   // latin-1 bytes F3 -> U+00F3, B3 -> U+00B3
  assert(s[0].notes[2].kind == NoteKind::Golden && s[0].notes[2].lyric == "a & b" && s[0].notes[2].startTick == 12);
  assert(s[1].notes[0].kind == NoteKind::Rap && s[1].notes[0].startTick == 16 && s[1].notes[1].kind == NoteKind::Freestyle);
  assert(r->tickToSec(8) == 0.5);
  // rejected inputs
  assert(!parseMelody("<MELODY Tempo=\"120\" Resolution=\"Demisemiquaver\"></MELODY>"));                       // no notes
  assert(!parseMelody("<MELODY Tempo=\"0\" Resolution=\"Demisemiquaver\"><SENTENCE><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE></MELODY>"));
  assert(!parseMelody("<MELODY Tempo=\"120\" Resolution=\"Weird\"><SENTENCE><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE></MELODY>"));
  assert(!parseMelody("<MELODY Tempo=\"120\" Resolution=\"Quaver\"><NOTE MidiNote=\"60\" Duration=\"1\"/></MELODY>"));      // note outside sentence
  assert(!parseMelody("<MELODY Tempo=\"120\" Resolution=\"Quaver\"><SENTENCE><NOTE MidiNote=\"60\" Duration=\"0\"/></SENTENCE></MELODY>"));
  assert(!parseMelody("<MELODY Tempo=\"120\" Resolution=\"Quaver\"><SENTENCE><NOTE MidiNote=\"200\" Duration=\"1\"/></SENTENCE></MELODY>"));
  assert(!parseMelody("<?xml version=\"1.0\" encoding=\"koi8-r\"?><MELODY Tempo=\"120\" Resolution=\"Quaver\"/>") );
  assert(!parseMelody("<MELODY Tempo=\"120\" Resolution=\"Quaver\"><SENTENCE><NOTE MidiNote=\"60\" Duration=\"4294967295\"/></SENTENCE></MELODY>"));
  assert(!parseMelody("<MELODY Tempo=\"120\" Resolution=\"Quaver\"><SENTENCE><NOTE MidiNote=60 Duration=\"1\"/></SENTENCE></MELODY>"));
  { auto d = parseMelody("<MELODY Tempo=\"120\" Resolution=\"Quaver\"><SENTENCE><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE>"
      "<SENTENCE Singer=\"Solo 1\"><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE><SENTENCE><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE>"
      "<SENTENCE Singer=\"Solo 2\"><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE><SENTENCE><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE>"
      "<SENTENCE Part=\"Chorus\"><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE><SENTENCE><NOTE MidiNote=\"60\" Duration=\"1\"/></SENTENCE></MELODY>");
    assert(d && d->sentences[0].singer == "" && d->sentences[1].singer == "Solo 1" && d->sentences[2].singer == "Solo 1" && d->sentences[3].singer == "Solo 2" && d->sentences[4].singer == "Solo 2" && d->sentences[5].singer == "" && d->sentences[6].singer == ""); }
  // scanner basics
  XmlScanner sc("<a x='1' y=\"&lt;\"><!-- c --><b/></a>"); XmlTag t;
  assert(sc.next(t).value() && t.name == "a" && *t.get("y") == "<"); assert(sc.next(t).value() && t.name == "b" && t.selfClosing);
  assert(sc.next(t).value() && t.closing); assert(!sc.next(t).value());
  std::mt19937 rng(9); std::string d = kDoc;
  for (int i = 0; i < 20000; i++) { std::string m = d; for (int k = 0; k < 3; k++) m[rng() % m.size()] = rng(); (void)parseMelody(m); }
}
