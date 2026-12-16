#include <cstdlib>
// Diagnostic CLI. Metadata and statistics only; there is deliberately no export/dump command.
#include "audio/mib_stream.hpp"
#include "core/melody.hpp"
#include "media/pkf.hpp"
#include "media/fnt.hpp"
#include "media/lua50.hpp"
#include "script/engine.hpp"
#include "script/lua_vm.hpp"
#include "media/strings.hpp"
#include "media/swf.hpp"
#include "media/tga.hpp"
#include "media/tx2.hpp"
#include "core/song_catalog.hpp"
#include "media/disc_probe.hpp"
#include "media/file_source.hpp"
#include "media/song_media.hpp"
#include "video/ipu_decoder.hpp"
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <cstdio>
#include <string>
using namespace kc;
static int fail(const char* m, int e = -1) { std::fprintf(stderr, "%s", m); if (e >= 0) std::fprintf(stderr, " (err %d)", e); std::fputc('\n', stderr); return 1; }
static double secs(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); }

static int mediaInfo(SongMedia& m) {
  auto h = parseIpuHeader(m.ipu()); auto x = parseIpuIndex(m.idx()); auto g = parseMih(m.mih());
  if (!h || !x || !g) return fail("header parse failed");
  uint64_t calc = uint64_t{g->channels} * g->blockBytes * g->blocksPerChannel;
  std::printf("ipu %ux%u frames=%u idxframes=%u first=%u lastInside=%d\n", h->width, h->height, h->frames, x->frames, x->offsets[0], x->offsets.back() < m.ipu().size());
  std::printf("mih ch=%u rate=%u block=%u blocks/ch=%u -> mib calc %llu actual %llu match=%d\n", g->channels, g->sampleRate, g->blockBytes, g->blocksPerChannel,
              (unsigned long long)calc, (unsigned long long)m.mib().size(), calc == m.mib().size());
  return 0;
}
static int audioStats(SongMedia& m) {  // streams the whole .mib through the decoder, keeps only statistics
  auto h = parseMih(m.mih()); if (!h) return fail("mih parse failed");
  if (uint64_t{h->channels} * h->blockBytes * h->blocksPerChannel != m.mib().size()) return fail("mih/mib size mismatch");
  MibStream ms(m.mib(), *h); std::vector<std::vector<int16_t>> blk; uint32_t invalid = 0;
  std::vector<double> ss(h->channels), pk(h->channels); std::vector<uint64_t> clip(h->channels), n(h->channels);
  auto t0 = std::chrono::steady_clock::now();
  for (;;) {
    auto r = ms.readBlock(blk, &invalid);
    if (!r) return fail("read error", (int)r.error());
    if (!*r) break;
    for (uint32_t c = 0; c < h->channels; c++) for (int16_t x : blk[c]) { ss[c] += double(x) * x; pk[c] = std::max(pk[c], std::fabs(double(x))); clip[c] += std::abs(x) >= 32767; n[c]++; }
  }
  for (uint32_t c = 0; c < h->channels; c++)
    std::printf("ch%u samples %llu (%.1fs) rms %.1f peak %.0f clipped %llu\n", c, (unsigned long long)n[c], double(n[c]) / h->sampleRate, std::sqrt(ss[c] / n[c]), pk[c], (unsigned long long)clip[c]);
  std::printf("invalid blocks %u, decode+read %.2fs for %.1f MB\n", invalid, secs(t0), m.mib().size() / 1048576.0);
  return 0;
}
static int videoStats(SongMedia& m) {  // decodes every frame in memory, prints statistics only
  auto vv = IpuVideo::open(m.ipu(), m.idx()); if (!vv) return fail("video open failed", (int)vv.error());
  uint32_t bad = 0; double grad = 0, gmax = 0; auto t0 = std::chrono::steady_clock::now();
  for (uint32_t i = 0; i < (*vv)->frames(); i++) {
    auto f = (*vv)->decode(i); if (!f) { bad++; continue; }
    double g = 0; for (int y = 0; y < f->height; y += 4) for (int x = 1; x < f->width; x++) g += std::abs(f->plane[0][y * f->stride[0] + x] - f->plane[0][y * f->stride[0] + x - 1]);
    g /= double(f->height / 4) * (f->width - 1); grad += g; gmax = std::max(gmax, g);
  }
  double t = secs(t0);
  std::printf("%dx%d frames %u decoded %u failed %u meanGrad %.2f maxGrad %.2f, %.2fs (%.0f fps)\n", (*vv)->width(), (*vv)->height(), (*vv)->frames(), (*vv)->frames() - bad, bad,
              grad / std::max<uint32_t>((*vv)->frames() - bad, 1), gmax, t, (*vv)->frames() / t);
  for (uint32_t i : {5000u % (*vv)->frames(), 10u, (*vv)->frames() - 1}) std::printf("random access frame %u: %s\n", i, (*vv)->decode(i) ? "ok" : "FAIL");
  return bad ? 1 : 0;
}

// PS3 package index: names, offsets and sizes only (no payload is read). usage: karaoke --pkf-info <file.pkf>
static int pkfInfo(const char* path) {
  auto s = openFileSource(path); if (!s) return fail("cannot open file (read-only)");
  auto ix = parsePkf(**s); if (!ix) return fail("pkf index parse failed", (int)ix.error());
  uint64_t bytes = 0; for (auto& e : ix->entries) bytes += e.size;
  std::printf("%s: %zu entries, index %llu bytes, data %llu bytes\n", path, ix->entries.size(), (unsigned long long)ix->dataStart, (unsigned long long)bytes);
  for (auto& e : ix->entries) std::printf("%10llu %10u  %s\n", (unsigned long long)e.offset, e.size, e.name.c_str());
  return 0;
}

int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[1]) == "--pkf-info") return pkfInfo(argv[2]);
  std::string cmd = argc > 3 ? argv[3] : "";
  if (cmd == "--melody-info" && argc == 6) argc = 5;  // optional variant is read from argv[5] below
  if (argc < 3 || std::string(argv[1]) != "--source" || (argc > 3 && cmd != "--ls" && cmd != "--peek" && cmd != "--pak-info" && cmd != "--catalog" && cmd != "--media-info" && cmd != "--audio-stats" && cmd != "--video-stats" && cmd != "--melody-info" && cmd != "--fnt-info" && cmd != "--tx2-info" && cmd != "--tex-survey" && cmd != "--txt-survey" && cmd != "--strings-info" && cmd != "--ext-survey" && cmd != "--swf-survey" && cmd != "--lua-survey" && cmd != "--lua-dis" && cmd != "--lua-run" && cmd != "--xml-info")) {
    std::fputs("usage: karaoke --source <iso|/dev/srN> [--ls <path> | --peek <path> <offset> | --pak-info <path> | --catalog <pak> <entry> | --media-info <id> | --audio-stats <id> | --video-stats <id> | --melody-info <id> [melody|melody_4..7] | --fnt-info <font name, e.g. helv_bold_16pt_ordered> | --tx2-info <font name> | --tex-survey | --txt-survey | --strings-info <entry> | --ext-survey <ext> | --swf-survey | --lua-survey | --lua-dis <script> | --lua-run <script>]\n", stderr);
    return 2;
  }
  auto s = openFileSource(argv[2]);
  if (!s) return fail("cannot open source (read-only)");
  auto p = probeDisc(**s);
  if (!p) return fail("read error during probe");
  std::printf("source: %s\nsize: %llu bytes\niso9660: %d\nudf: %d\nvolume: %s\n", (*s)->identity().c_str(), (unsigned long long)(*s)->size(), p->iso9660, p->udf, p->volumeId.c_str());
  if (cmd.empty()) return 0;
  if (cmd == "--fnt-info") {  // glyph table summary of a game font; no bitmaps involved
    if (argc != 5) return fail("font name required");
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    auto e = (*m)->eeEntry(std::string("font\\") + argv[4], "fnt");
    if (!e) return fail("font not found");
    auto f = parseFnt(*e);
    if (!f) return fail("fnt parse failed", (int)f.error());
    uint16_t lo = 0xFFFF, hi = 0; int wmin = 255, wmax = 0; for (auto& g : f->glyphs) { lo = std::min(lo, g.code); hi = std::max(hi, g.code); wmin = std::min<int>(wmin, g.width); wmax = std::max<int>(wmax, g.width); }
    const uint16_t pl[] = {0x105, 0x107, 0x119, 0x142, 0x144, 0xF3, 0x15B, 0x17A, 0x17C, 0x104, 0x106, 0x118, 0x141, 0x143, 0xD3, 0x15A, 0x179, 0x17B};
    int have = 0; for (auto c : pl) have += f->has(c);
    std::printf("font %s: %zu glyphs, codes U+%04X..U+%04X, width %d..%d px, Polish letters %d/18, tail %llu bytes\n", argv[4], f->glyphs.size(), lo, hi, wmin, wmax, have, (unsigned long long)f->tailSize);
    return 0;
  }
  if (cmd == "--tx2-info") {  // atlas size and a smoothness figure (low = coherent glyphs); pixels are not printed or kept
    if (argc != 5) return fail("font name required");
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    auto e = (*m)->eeEntry(std::string("font\\") + argv[4], "tx2");
    if (!e) return fail("texture not found");
    auto t = parseTx2(*e);
    if (!t) return fail("tx2 parse failed", (int)t.error());
    double d = 0; size_t ink = 0, w = t->width, h = t->height;
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) { int v = t->index[y * w + x]; ink += v >= 8; if (x + 1 < w) d += std::abs(v - t->index[y * w + x + 1]); if (y + 1 < h) d += std::abs(v - t->index[(y + 1) * w + x]); }
    std::printf("tx2 %s: %zux%zu, smoothness %.2f, ink %.1f%%\n", argv[4], w, h, d / double(w * h), 100.0 * double(ink) / double(w * h));
    return 0;
  }
  if (cmd == "--tex-survey") {  // one line per tx2/tga entry: header facts only, no pixels
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    for (auto& en : (*m)->eeIndex().entries) {
      if (en.ext != "tx2" && en.ext != "tga") continue;
      auto e = (*m)->eeEntry(en.name, en.ext); uint8_t h[0x60] = {}; size_t n = 0; if (auto r = e->readAt(0, h, sizeof h)) n = *r;
      auto w = [&](int i) { return unsigned(h[4 * i] | h[4 * i + 1] << 8 | h[4 * i + 2] << 16 | unsigned(h[4 * i + 3]) << 24); };
      if (en.ext == "tx2" && n >= 0x60) { auto t = parseTx2(*e); std::printf("tx2 %-44s size %7u dim %ux%u w1=%u w2=%x w16=%u w17=%x w18=%x w19=%x w20=%x w21=%x parse=%s\n", en.name.c_str(), en.size, w(3) & 0xffff, w(3) >> 16, w(1), w(2), w(16), w(17), w(18), w(19), w(20), w(21), t ? "ok" : "no"); }
      else if (en.ext == "tga") { auto t = parseTga(*e); unsigned amax = 0, amin = 255; if (t) for (size_t i = 3; i < t->rgba.size(); i += 4) { amax = std::max<unsigned>(amax, t->rgba[i]); amin = std::min<unsigned>(amin, t->rgba[i]); } std::printf("tga %-44s size %7u %s", en.name.c_str(), en.size, t ? "" : "parse=no"); if (t) std::printf("dim %ux%u alpha %u..%u", t->width, t->height, amin, amax); std::printf("\n"); }
    }
    return 0;
  }
  if (cmd == "--txt-survey") {  // one line per txt entry: size and first bytes (format study)
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    for (auto& en : (*m)->eeIndex().entries) {
      if (en.ext != "txt") continue;
      auto e = (*m)->eeEntry(en.name, en.ext); uint8_t h[32] = {}; if (auto r = e->readAt(0, h, sizeof h); !r) continue;
      std::printf("txt %-40s size %6u head", en.name.c_str(), en.size); for (int i = 0; i < 32; i++) std::printf(" %02x", h[i]); std::printf("\n");
    }
    return 0;
  }
  if (cmd == "--strings-info") {  // line count of a game string table; KC_STRINGS_SAMPLE=n prints the first n lines (format study, console only)
    if (argc != 5) return fail("entry name required, e.g. strings\\common\\misc\\polish");
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    auto e = (*m)->eeEntry(argv[4], "txt"); if (!e) return fail("entry not found");
    if (std::string(argv[4]).ends_with("\\ids")) {   // ASCII id list: report count and the largest number
      auto d = parseStringIds(*e); if (!d) return fail("ids parse failed", (int)d.error());
      uint32_t mx = 0; for (auto& it : d->items) mx = std::max(mx, it.second);
      std::printf("%s: %zu ids, max number %u\n", argv[4], d->items.size(), mx);
      if (const char* n = std::getenv("KC_STRINGS_SAMPLE")) for (size_t i = 0; i < d->items.size() && i < size_t(std::atoi(n)); i++) std::printf("%3zu: %s = %u\n", i, d->items[i].first.c_str(), d->items[i].second);
      return 0;
    }
    auto t = parseStrings(*e); if (!t) return fail("strings parse failed", (int)t.error());
    size_t empty = 0, bytes = 0; for (auto& l : t->lines) { empty += l.empty(); bytes += l.size(); }
    std::printf("%s: %zu lines, %zu empty, %zu UTF-8 bytes\n", argv[4], t->lines.size(), empty, bytes);
    if (const char* n = std::getenv("KC_STRINGS_SAMPLE")) for (size_t i = 0; i < t->lines.size() && i < size_t(std::atoi(n)); i++) std::printf("%3zu: %s\n", i, t->lines[i].c_str());
    return 0;
  }
  if (cmd == "--ext-survey") {  // entries of one extension: name, size, first 16 bytes (format study)
    if (argc != 5) return fail("extension required");
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    for (auto& en : (*m)->eeIndex().entries) {
      if (en.ext != argv[4]) continue;
      auto e = (*m)->eeEntry(en.name, en.ext); uint8_t h[32] = {}; if (auto r = e->readAt(0, h, sizeof h); !r) continue;
      std::printf("%s %-44s size %7u head", en.ext.c_str(), en.name.c_str(), en.size); for (int i = 0; i < 32; i++) std::printf(" %02x", h[i]); std::printf("\n");
    }
    return 0;
  }
  if (cmd == "--swf-survey") {  // header + tag statistics of every swf entry; KC_SWF_TAGS=1 also lists tag types per file
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    std::map<uint16_t, std::pair<size_t, size_t>> total; size_t ok = 0, bad = 0;
    for (auto& en : (*m)->eeIndex().entries) {
      if (en.ext != "swf") continue;
      auto e = (*m)->eeEntry(en.name, en.ext); auto s = parseSwf(*e);
      if (!s) { bad++; std::printf("swf %-44s size %7u parse failed (%d)\n", en.name.c_str(), en.size, (int)s.error()); continue; }
      ok++; std::map<uint16_t, size_t> c; size_t nested = 0; for (auto& t : s->tags) { c[t.code]++; total[t.code].first++; total[t.code].second += t.length; nested += t.depth > 0; }
      std::printf("swf %-44s v%u %ux%u px %.1f fps %u frames, %zu tags (%zu nested), %zu kinds\n", en.name.c_str(), s->version, (s->xMax - s->xMin) / 20, (s->yMax - s->yMin) / 20, s->frameRate, s->frameCount, s->tags.size(), nested, c.size());
    }
    if (std::getenv("KC_SWF_DETAIL")) {   // distinct frame labels, action opcodes and action strings over all files (identifiers, not text content)
      std::map<std::string, int> labels, strs; std::map<int, int> ops; size_t badAct = 0;
      for (auto& en : (*m)->eeIndex().entries) {
        if (en.ext != "swf") continue;
        auto e = (*m)->eeEntry(en.name, en.ext); std::vector<uint8_t> raw(e->size()); (void)e->readAt(0, raw.data(), raw.size()); auto s = parseSwfBytes(raw.data(), raw.size()); if (!s) continue;
        for (auto& t : s->tags) {
          if (t.code == 43) labels[std::string(reinterpret_cast<const char*>(&raw[t.offset]), strnlen(reinterpret_cast<const char*>(&raw[t.offset]), t.length))]++;
          if (t.code == 12) { auto a = parseSwfActions(&raw[t.offset], t.length); if (!a) { badAct++; continue; }
            for (auto& x : *a) { ops[x.op]++; if (x.op == 0x83 || x.op == 0x8B || x.op == 0x8C || x.op == 0x81 || x.op == 0x9A) strs[std::string(reinterpret_cast<const char*>(&raw[t.offset + x.offset]), strnlen(reinterpret_cast<const char*>(&raw[t.offset + x.offset]), x.length))]++; } }
        }
      }
      std::map<int, int> placeFlags, bmpFmt, fillTypes; std::map<std::string, int> bmpSizes; size_t shapesParsed = 0, shapesStopped = 0, lines = 0;
      for (auto& en : (*m)->eeIndex().entries) {
        if (en.ext != "swf") continue;
        auto e = (*m)->eeEntry(en.name, en.ext); std::vector<uint8_t> raw(e->size()); (void)e->readAt(0, raw.data(), raw.size()); auto s = parseSwfBytes(raw.data(), raw.size()); if (!s) continue;
        for (auto& t : s->tags) {
          const uint8_t* b = raw.data() + t.offset;
          if (t.code == 26 && t.length >= 3) placeFlags[b[0]]++;
          if ((t.code == 20 || t.code == 36) && t.length >= 7) { bmpFmt[t.code * 10 + b[2]]++; bmpSizes[std::to_string(b[3] | b[4] << 8) + "x" + std::to_string(b[5] | b[6] << 8)]++; }
          if (t.code == 2 || t.code == 22 || t.code == 32) { auto st = parseSwfShapeStyles(b, t.length, t.code); if (!st) { shapesStopped++; continue; } shapesParsed++; lines += st->lineStyles; for (auto& f : st->fills) fillTypes[f.type]++; }
        }
      }
      std::printf("PlaceObject2 flag bytes:"); for (auto& [f, c] : placeFlags) std::printf(" %02x:%d", f, c);
      std::printf("\nlossless bitmaps (tag*10+format; 200/360 + 3=8bit, 4=15bit, 5=24/32bit):"); for (auto& [f, c] : bmpFmt) std::printf(" %d:%d", f, c);
      std::printf("\nbitmap sizes:"); for (auto& [f, c] : bmpSizes) std::printf(" %s(%d)", f.c_str(), c);
      std::printf("\nfill style types (0 solid, 10/12 gradient, 40-43 bitmap):"); for (auto& [f, c] : fillTypes) std::printf(" %02x:%d", f, c);
      std::printf("\nshapes with parsed style lists: %zu, failed: %zu, line styles in total: %zu\n", shapesParsed, shapesStopped, lines);
      std::printf("action bodies that failed to parse: %zu\nopcodes:", badAct); for (auto& [o, c] : ops) std::printf(" %02x:%d", o, c);
      std::printf("\nframe labels (%zu distinct):", labels.size()); for (auto& [l, c] : labels) std::printf(" %s(%d)", l.c_str(), c);
      std::printf("\nGetURL/target strings (%zu distinct):", strs.size()); for (auto& [l, c] : strs) std::printf(" [%s](%d)", l.c_str(), c); std::printf("\n");
    }
    std::printf("parsed %zu, failed %zu. tag histogram (count, body bytes):\n", ok, bad);
    for (auto& [code, v] : total) std::printf("  %3u %-20s %7zu %9zu\n", code, swfTagName(code), v.first, v.second);
    return 0;
  }
  if (cmd == "--lua-survey") {  // structure statistics of every Lua 5.0 chunk; names of globals and methods used (API surface), no other constants
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    std::map<std::string, int> getG, setG, methods, fields; std::map<int, size_t> ops; size_t files = 0, bad = 0, funcs = 0, instr = 0;
    std::map<int, int> varargs; std::vector<std::string> forCtx;
    std::function<void(const LuaProto&)> walk = [&](const LuaProto& f) {
      varargs[f.isVararg]++;
      for (size_t pc = 0; pc < f.code.size(); pc++) { const uint32_t i = f.code[pc];
        if (luaOp(i) == LuaOp::ForLoop) { std::string c; const size_t top = size_t(int64_t(pc) + 1 + luaSBx(i)); for (size_t q = top >= 6 ? top - 6 : 0; q <= top && q < f.code.size(); q++) c += std::string(luaOpName(luaOp(f.code[q]))) + "(A" + std::to_string(luaA(f.code[q])) + ") "; forCtx.push_back(c + "sBx=" + std::to_string(luaSBx(i))); }
        ops[int(luaOp(i))]++; const LuaOp o = luaOp(i);
        auto kname = [&](uint32_t idx) { return idx < f.k.size() && f.k[idx].type == LuaConst::String ? f.k[idx].str : std::string("?"); };
        if (o == LuaOp::GetGlobal) getG[kname(luaBx(i))]++; else if (o == LuaOp::SetGlobal) setG[kname(luaBx(i))]++;
        else if (o == LuaOp::Self && luaC(i) >= kLuaMaxStack) methods[kname(luaC(i) - kLuaMaxStack)]++;
        else if (o == LuaOp::GetTable && luaC(i) >= kLuaMaxStack) fields[kname(luaC(i) - kLuaMaxStack)]++;
      }
      for (auto& p : f.protos) walk(p);
    };
    for (auto& en : (*m)->eeIndex().entries) {
      if (en.ext != "lua") continue;
      auto e = (*m)->eeEntry(en.name, en.ext); auto c = parseLua50(*e);
      if (!c) { bad++; std::printf("lua %-44s size %6u parse failed (%d)\n", en.name.c_str(), en.size, (int)c.error()); continue; }
      files++; funcs += c->functionCount; instr += c->instructionCount; walk(c->main);
    }
    std::printf("parsed %zu, failed %zu, %zu functions, %zu instructions\nopcodes:", files, bad, funcs, instr);
    for (auto& [o, c] : ops) std::printf(" %s:%zu", luaOpName(LuaOp(o)), c);
    auto dump = [](const char* t, const std::map<std::string, int>& mp) { std::printf("\n%s (%zu distinct):", t, mp.size()); for (auto& [k, v] : mp) std::printf(" %s(%d)", k.c_str(), v); };
    std::printf("\nisVararg values:"); for (auto& [v, c] : varargs) std::printf(" %d:%d", v, c); std::printf("\nFORLOOP contexts:"); for (auto& c : forCtx) std::printf(" [%s]", c.c_str());
    dump("globals read", getG); dump("globals written", setG); dump("method names (SELF)", methods); dump("table fields read (GETTABLE with constant key)", fields); std::printf("\n");
    return 0;
  }
  if (cmd == "--lua-run") {  // run one script's main chunk through the Engine (see script/engine.hpp); KC_LUA_ARGS=1 traces stubbed calls with arguments
    if (argc != 5) return fail("script entry name required, e.g. scripts\\startupscript");
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    Engine en(**m);
    if (std::getenv("KC_LUA_ARGS")) en.trace = [](const std::string& p, const std::vector<kc::lua::Value>& a) {
      std::printf("  %s(", p.c_str()); bool first = true;
      for (auto& v : a) { if (!first) std::printf(", "); first = false; if (v.type() == kc::lua::Value::T::String) std::printf("\"%s\"", v.str().c_str()); else if (v.type() == kc::lua::Value::T::Table) std::printf(v.tbl()->stub ? "<obj>" : "{table}"); else if (v.type() == kc::lua::Value::T::Function) std::printf("function"); else std::printf("%s", kc::lua::Vm::toString(v).c_str()); }
      std::printf(")\n"); };
    const bool ok = en.run(argv[4]);
    if (const char* tr = std::getenv("KC_TRANSITIONS")) {   // dump registered transitions whose from/to contain the given text ("" = all)
      auto argText = [](const kc::TArg& a) { char b[64]; switch (a.kind) { case kc::TArg::Num: std::snprintf(b, sizeof b, "%g", a.num); return std::string(b); case kc::TArg::Str: return "\"" + a.str + "\""; case kc::TArg::Region: return "region#" + std::to_string(int(a.num)); case kc::TArg::Seq: return "seq#" + std::to_string(int(a.num)); default: return "event#" + std::to_string(int(a.num)); } };
      for (auto& t : en.transitions) { if (*tr && (t.from + ">" + t.to).find(tr) == std::string::npos) continue;
        std::printf("transition %s -> %s: %zu regions, %zu sequences\n", t.from.c_str(), t.to.c_str(), t.regions.size(), t.sequences.size());
        for (size_t i = 0; i < t.regions.size(); i++) std::printf("  region#%zu %s (%g,%g) %gx%g\n", i, t.regions[i].name.c_str(), t.regions[i].x, t.regions[i].y, t.regions[i].w, t.regions[i].h);
        for (size_t i = 0; i < t.sequences.size(); i++) { std::printf("  seq#%zu:", i); for (int e : t.sequences[i]) { std::printf(" %s(", t.events[size_t(e)].name.c_str()); for (size_t k = 0; k < t.events[size_t(e)].args.size(); k++) std::printf("%s%s", k ? "," : "", argText(t.events[size_t(e)].args[k]).c_str()); std::printf(")"); } std::printf("\n"); } }
    }
    std::printf("%s: %s%s%s. language %s, guides %zu, movies %zu, transitions %zu, cached scripts %zu, stubbed calls %zu distinct\n", argv[4], ok ? "ran" : "FAILED", ok ? "" : " - ", ok ? "" : en.lastError.c_str(), en.language.c_str(), en.guides.size(), en.movies.size(), en.transitions.size(), en.cached.size(), en.unknownCalls.size());
    std::vector<std::pair<int, std::string>> top; for (auto& [k, v] : en.unknownCalls) top.emplace_back(v, k); std::sort(top.rbegin(), top.rend());
    std::printf("stubbed:"); for (size_t i = 0; i < top.size() && i < 40; i++) std::printf(" %s(%d)", top[i].second.c_str(), top[i].first); std::printf("\n");
    return ok ? 0 : 1;
  }
  if (cmd == "--xml-info") {  // first KC_XML_BYTES (default 3000) bytes of a non-song XML entry, console only (format study)
    if (argc != 5) return fail("entry name required, e.g. menustyle\\textures_new");
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376"); if (!m) return fail("media open failed", (int)m.error());
    auto e = (*m)->eeEntry(argv[4], "xml"); if (!e) return fail("entry not found");
    const char* nb = std::getenv("KC_XML_BYTES"); const size_t want = nb ? size_t(std::atoi(nb)) : 3000;
    std::string b(std::min<uint64_t>(e->size(), std::min<size_t>(want, 1u << 20)), '\0');
    if (auto r = e->readAt(0, b.data(), b.size()); !r) return fail("read failed", (int)r.error());
    std::printf("size %llu\n%s\n", (unsigned long long)e->size(), b.c_str());
    return 0;
  }
  if (cmd == "--lua-dis") {  // disassembly of one script to the console (format study; nothing is saved)
    if (argc != 5) return fail("script entry name required, e.g. scripts\\bestof3");
    auto m = SongMedia::open(argv[2], std::getenv("KC_SONG") ? std::getenv("KC_SONG") : "22376");
    if (!m) return fail("media open failed", (int)m.error());
    auto e = (*m)->eeEntry(argv[4], "lua"); if (!e) return fail("entry not found");
    auto c = parseLua50(*e); if (!c) return fail("lua parse failed", (int)c.error());
    std::function<void(const LuaProto&, int)> dis = [&](const LuaProto& f, int d) {
      std::printf("%*sfunction line %u: %zu instr, %zu consts, %zu protos, %u params%s, %u upvalues, %zu locals named\n", d * 2, "", f.lineDefined, f.code.size(), f.k.size(), f.protos.size(), f.numParams, f.isVararg ? "+varargs" : "", f.nups, f.localNames.size());
      for (size_t q = 0; q < f.k.size(); q++) { auto& k = f.k[q]; std::printf("%*sK%zu = %s", d * 2 + 2, "", q, k.type == LuaConst::String ? "\"" : ""); if (k.type == LuaConst::String) std::printf("%s\"\n", k.str.c_str()); else if (k.type == LuaConst::Number) std::printf("%g\n", k.num); else std::printf("nil\n"); }
      for (size_t pc = 0; pc < f.code.size(); pc++) { const uint32_t i = f.code[pc];
        std::printf("%*s%4zu %08x %-10s A=%u B=%u C=%u Bx=%u", d * 2 + 2, "", pc, i, luaOpName(luaOp(i)), luaA(i), luaB(i), luaC(i), luaBx(i));
        const LuaOp o = luaOp(i); if ((o == LuaOp::GetGlobal || o == LuaOp::SetGlobal || o == LuaOp::LoadK) && luaBx(i) < f.k.size()) { auto& k = f.k[luaBx(i)]; if (k.type == LuaConst::String) std::printf("  ; \"%s\"", k.str.c_str()); else if (k.type == LuaConst::Number) std::printf("  ; %g", k.num); else std::printf("  ; nil"); }
        std::printf("\n"); }
      for (auto& p : f.protos) dis(p, d + 1);
    };
    dis(c->main, 0); return 0;
  }
  if (cmd == "--melody-info") {  // note chart statistics only; lyrics are never printed
    if (argc != 5) return fail("song id required");
    std::string name = std::string("export\\") + argv[4] + "\\" + (std::getenv("KC_MELODY_VARIANT") ? std::getenv("KC_MELODY_VARIANT") : "melody");
    auto m = SongMedia::open(argv[2], argv[4]);
    if (!m) return fail("song media open failed", (int)m.error());
    auto e = (*m)->eeEntry(name);
    if (!e || e->size() > (4u << 20)) return fail("melody entry missing or too large");
    std::string buf(e->size(), '\0');
    auto r = e->readAt(0, buf.data(), buf.size());
    if (!r || *r != buf.size()) return fail("read failed");
    auto me = parseMelody(buf);
    if (!me) return fail("melody parse failed", (int)me.error());
    size_t n = 0, k[5] = {}; for (auto& sn : me->sentences) for (auto& nt : sn.notes) { n++; k[(int)nt.kind]++; }
    std::printf("%s bpm %.2f sentences %zu notes %zu (rest %zu normal %zu golden %zu rap %zu freestyle %zu) ticks %u = %.1fs\n", name.c_str(), me->bpm, me->sentences.size(), n, k[0], k[1], k[2], k[3], k[4], me->totalTicks, me->tickToSec(me->totalTicks));
    return 0;
  }
  if (cmd == "--media-info" || cmd == "--audio-stats" || cmd == "--video-stats") {
    if (argc != 5) return fail("song id required");
    auto m = SongMedia::open(argv[2], argv[4]);
    if (!m) return fail("song media open failed", (int)m.error());
    return cmd == "--media-info" ? mediaInfo(**m) : cmd == "--audio-stats" ? audioStats(**m) : videoStats(**m);
  }
  auto v = UdfVolume::open(**s);
  if (!v) return fail("UDF open failed", (int)v.error());
  if (cmd == "--ls") {
    if (argc != 5) return fail("path required");
    auto l = (*v)->list(argv[4]);
    if (!l) return fail("list failed", (int)l.error());
    for (auto& e : *l) std::printf("%c %12llu %s\n", e.isDir ? 'd' : 'f', (unsigned long long)e.size, e.name.c_str());
    return 0;
  }
  if (argc < 5) return fail("path required");
  auto f = (*v)->openFile(argv[4]);
  if (!f) return fail("open failed", (int)f.error());
  if (cmd == "--peek") {  // format analysis: hex of at most 256 bytes
    unsigned long long off = argc == 6 ? std::stoull(argv[5]) : 0;
    unsigned char b[256]; uint64_t sz = (*f)->size();
    auto n = (*f)->readAt(off, b, off + 256 <= sz ? 256 : (size_t)(sz - off));
    if (!n) return fail("read failed");
    for (size_t i = 0; i < *n; i++) std::printf("%02x%s", b[i], (i % 16 == 15) ? "\n" : " ");
    std::puts(""); return 0;
  }
  auto ix = parsePak(**f);
  if (!ix) return fail("PAK index parse failed", (int)ix.error());
  if (cmd == "--pak-info") {  // index only, no payload read
    std::printf("magic %s stamp %s field1c %u hash %d entries %zu\n", ix->magic.c_str(), ix->stamp.c_str(), ix->field1c, ix->hasHash, ix->entries.size());
    for (size_t i = 0; i < ix->entries.size(); i++) { auto& e = ix->entries[i]; std::printf("%4zu %12llu %10u %-3s %s\n", i, (unsigned long long)e.offset, e.size, e.ext.c_str(), e.name.c_str()); }
    return 0;
  }
  if (argc != 6) return fail("entry name required");  // --catalog: song metadata (title/artist/length) printed only
  for (auto& e : ix->entries) if (e.name == argv[5]) {
    if (e.size > (4u << 20)) return fail("entry too large for catalog");
    SubSource sub(**f, e.offset, e.size, e.name); std::string buf(e.size, '\0');
    auto r = sub.readAt(0, buf.data(), buf.size());
    if (!r || *r != buf.size()) return fail("read failed");
    auto songs = parseSongSet(buf);
    if (!songs) return fail("catalog parse failed", (int)songs.error());
    for (auto& g : *songs) std::printf("%u\t%.1fs\t%.1fbpm\t%s\t%s - %s\n", g.id, g.durationSec, g.bpm, g.duet ? "duet" : "solo", g.artist.c_str(), g.title.c_str());
    return 0;
  }
  return fail("entry not found");
}
