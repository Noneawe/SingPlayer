#include "media/swf_movie.hpp"
#include "media/swf.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <zlib.h>
namespace kc {
namespace {
struct Mat {
  double a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
  void apply(double x, double y, double& ox, double& oy) const { ox = a * x + c * y + tx; oy = b * x + d * y + ty; }
  Mat then(const Mat& o) const {   // this first, then o
    return {o.a * a + o.c * b, o.b * a + o.d * b, o.a * c + o.c * d, o.b * c + o.d * d, o.a * tx + o.c * ty + o.tx, o.b * tx + o.d * ty + o.ty};
  }
  bool inverse(Mat& r) const { const double det = a * d - b * c; if (std::fabs(det) < 1e-12) return false;
    r.a = d / det; r.b = -b / det; r.c = -c / det; r.d = a / det; r.tx = -(r.a * tx + r.c * ty); r.ty = -(r.b * tx + r.d * ty); return true; }
};
struct CX {   // out = in * m + a (0..1 floats); order: r g b a
  float m[4] = {1, 1, 1, 1}, a[4] = {0, 0, 0, 0};
  CX then(const CX& o) const { CX r; for (int i = 0; i < 4; i++) { r.m[i] = m[i] * o.m[i]; r.a[i] = a[i] * o.m[i] + o.a[i]; } return r; }
};
struct Rd {
  const uint8_t* p; size_t n; size_t pos = 0; bool bad = false; size_t bit = 0;
  uint32_t u8() { if (pos >= n) { bad = true; return 0; } return p[pos++]; }
  uint32_t u16() { uint32_t a = u8(); return a | u8() << 8; }
  uint32_t u32() { uint32_t a = u16(); return a | u16() << 16; }
  void align() { if (bit) { pos += 1; bit = 0; } }
  uint32_t bits(int k) { uint32_t v = 0; for (int i = 0; i < k; i++) { if (pos >= n) { bad = true; return 0; } v = v << 1 | ((p[pos] >> (7 - bit)) & 1); if (++bit == 8) { bit = 0; pos++; } } return v; }
  int32_t sbits(int k) { const uint32_t v = bits(k); return k && (v >> (k - 1)) ? int32_t(v | (k >= 32 ? 0u : ~0u << k)) : int32_t(v); }
  std::string cstr() { std::string s; while (pos < n && p[pos]) s += char(p[pos++]); if (pos >= n) bad = true; else pos++; return s; }
  Mat matrix() {
    align(); Mat m;
    if (bits(1)) { const int k = int(bits(5)); m.a = sbits(k) / 65536.0; m.d = sbits(k) / 65536.0; }
    if (bits(1)) { const int k = int(bits(5)); m.b = sbits(k) / 65536.0; m.c = sbits(k) / 65536.0; }
    const int k = int(bits(5)); m.tx = sbits(k); m.ty = sbits(k); align(); return m;
  }
  CX cxform() {
    align(); CX c; const bool add = bits(1), mul = bits(1); const int k = int(bits(4));
    if (mul) for (int i = 0; i < 4; i++) c.m[i] = sbits(k) / 256.f;
    if (add) for (int i = 0; i < 4; i++) c.a[i] = sbits(k) / 255.f;
    align(); return c;
  }
  void rect() { align(); const int k = int(bits(5)); bits(4 * k); align(); }
};
struct Fill { uint8_t type = 0; uint32_t rgba = 0; uint16_t bitmap = 0; Mat m; };
struct Edge { double x0, y0, x1, y1; uint32_t l, r; };
struct Shape { std::vector<Fill> fills; std::vector<Edge> edges; double minY = 0, maxY = 0; };
struct Bitmap { int w = 0, h = 0; std::vector<float> px; };   // premultiplied rgba floats
struct Cmd { bool remove = false; uint8_t flags = 0; uint16_t depth = 0, id = 0, clip = 0; Mat m; CX cx; };
struct Act { uint8_t op; uint16_t arg; };
struct Frame { std::vector<Cmd> cmds; std::vector<Act> acts; };
struct Timeline { std::vector<Frame> frames; std::map<std::string, int> labels; };
struct Obj {
  uint16_t id = 0, clip = 0; Mat m; CX cx; bool hasTl = false;
  int frame = -1; bool playing = true, fresh = true; std::map<uint16_t, Obj> dl;
};
}
struct SwfMovieData {
  int w = 0, h = 0; double fps = 0; uint32_t bg = 0xFFFFFFFFu; double x0 = 0, y0 = 0;
  std::map<uint16_t, Shape> shapes; std::map<uint16_t, Bitmap> bitmaps; std::map<uint16_t, Timeline> sprites;
  Timeline root; Obj rootObj;
  size_t bitmapFloats = 0;
};
namespace {
constexpr size_t kMaxEdges = 400000, kMaxBitmapFloats = 64u << 20;
bool parseShape(Rd& r, uint16_t code, Shape& s) {
  const bool wide = code != 2, alpha = code == 32;
  r.rect();
  auto styles = [&]() {
    size_t nf = r.u8(); if (nf == 0xFF && wide) nf = r.u16();
    if (s.fills.size() + nf > 8192) { r.bad = true; return; }
    for (size_t k = 0; k < nf && !r.bad; k++) {
      Fill f; f.type = uint8_t(r.u8());
      if (f.type == 0) { const uint32_t rr = r.u8(), g = r.u8(), b = r.u8(), a = alpha ? r.u8() : 255; f.rgba = rr | g << 8 | b << 16 | a << 24; }
      else if (f.type >= 0x40 && f.type <= 0x43) { f.bitmap = uint16_t(r.u16()); f.m = r.matrix(); }
      else { r.bad = true; return; }
      s.fills.push_back(f);
    }
    size_t nl = r.u8(); if (nl == 0xFF && wide) nl = r.u16();
    for (size_t k = 0; k < nl && !r.bad; k++) { r.u16(); r.u8(); r.u8(); r.u8(); if (alpha) r.u8(); }
  };
  styles(); if (r.bad) return false;
  size_t base = 0;   // global (1-based) fill number = base + local number
  r.align(); int nfb = int(r.bits(4)), nlb = int(r.bits(4));
  double x = 0, y = 0; uint32_t fl = 0, fr = 0;
  auto addEdge = [&](double ax, double ay, double bx, double by) {
    if ((fl == 0 && fr == 0) || ay == by) return;
    if (s.edges.size() >= kMaxEdges) { r.bad = true; return; }
    s.edges.push_back({ax, ay, bx, by, fl ? uint32_t(base + fl) : 0, fr ? uint32_t(base + fr) : 0});
  };
  while (!r.bad) {
    if (r.bits(1)) {
      if (r.bits(1)) {
        const int k = int(r.bits(4)) + 2; double dx = 0, dy = 0;
        if (r.bits(1)) { dx = r.sbits(k); dy = r.sbits(k); } else if (r.bits(1)) dy = r.sbits(k); else dx = r.sbits(k);
        addEdge(x, y, x + dx, y + dy); x += dx; y += dy;
      } else {
        const int k = int(r.bits(4)) + 2; const double cx = x + r.sbits(k), cy = y + r.sbits(k), ax = cx + r.sbits(k), ay = cy + r.sbits(k);
        constexpr int N = 8; double px = x, py = y;
        for (int i = 1; i <= N; i++) { const double t = double(i) / N, u = 1 - t, qx = u * u * x + 2 * u * t * cx + t * t * ax, qy = u * u * y + 2 * u * t * cy + t * t * ay; addEdge(px, py, qx, qy); px = qx; py = qy; }
        x = ax; y = ay;
      }
    } else {
      const uint32_t f = r.bits(5); if (f == 0) break;
      if (f & 1) { const int k = int(r.bits(5)); x = r.sbits(k); y = r.sbits(k); }
      if (f & 2) fl = r.bits(nfb);
      if (f & 4) fr = r.bits(nfb);
      if (f & 8) r.bits(nlb);
      if (f & 16) { r.align(); base = s.fills.size(); styles(); fl = fr = 0; r.align(); nfb = int(r.bits(4)); nlb = int(r.bits(4)); }
    }
  }
  return !r.bad;
}
bool inflateBitmap(Rd& r, uint16_t code, SwfMovieData& md, uint16_t id) {
  const uint32_t fmt = r.u8(), w = r.u16(), h = r.u16(); if (r.bad || fmt != 5 || w == 0 || h == 0 || w > 4096 || h > 4096) return false;
  if (md.bitmapFloats + size_t(w) * h * 4 > kMaxBitmapFloats) return false;
  std::vector<uint8_t> raw(size_t(w) * h * 4); uLongf got = raw.size();
  if (uncompress(raw.data(), &got, r.p + r.pos, uLong(r.n - r.pos)) != Z_OK || got != raw.size()) return false;
  bool premul = true; for (size_t i = 0; i < raw.size() && premul; i += 4) if (code == 36 && (raw[i + 1] > raw[i] || raw[i + 2] > raw[i] || raw[i + 3] > raw[i])) premul = false;
  Bitmap b; b.w = int(w); b.h = int(h); b.px.resize(raw.size());
  for (size_t i = 0; i < raw.size(); i += 4) {
    const float a = code == 36 ? raw[i] / 255.f : 1.f; const float k = premul && code == 36 ? 1.f : a;
    b.px[i] = raw[i + 1] / 255.f * k; b.px[i + 1] = raw[i + 2] / 255.f * k; b.px[i + 2] = raw[i + 3] / 255.f * k; b.px[i + 3] = a;
  }
  md.bitmapFloats += b.px.size(); md.bitmaps[id] = std::move(b); return true;
}
bool walk(const uint8_t* p, size_t off, size_t end, Timeline& tl, SwfMovieData& md, int depth) {
  if (depth > 8) return false;
  Frame fr; int pendingLabel = -1; std::string label;
  while (off + 2 <= end) {
    const uint16_t h = uint16_t(p[off] | p[off + 1] << 8); off += 2;
    const uint16_t code = h >> 6; uint64_t len = h & 63;
    if (len == 63) { if (off + 4 > end) return false; len = p[off] | p[off + 1] << 8 | p[off + 2] << 16 | uint32_t(p[off + 3]) << 24; off += 4; }
    if (off + len > end) return false;
    Rd r{p + off, size_t(len)}; const size_t bodyOff = off; off += len;
    switch (code) {
      case 0: return true;
      case 1: if (tl.frames.size() >= 20000) return false; tl.frames.push_back(std::move(fr)); fr = Frame(); break;
      case 9: if (depth == 0) md.bg = r.u8() | r.u8() << 8 | r.u8() << 16 | 0xFF000000u; break;
      case 43: { const std::string l = r.cstr(); if (!r.bad && !tl.labels.count(l)) tl.labels[l] = int(tl.frames.size()); break; }
      case 2: case 22: case 32: { const uint16_t id = uint16_t(r.u16()); Shape sh; if (r.bad || !parseShape(r, code, sh)) return false; md.shapes[id] = std::move(sh); break; }
      case 20: case 36: { const uint16_t id = uint16_t(r.u16()); if (r.bad || !inflateBitmap(r, code, md, id)) return false; break; }
      case 39: { const uint16_t id = uint16_t(r.u16()); r.u16(); if (r.bad) return false; Timeline sub; if (!walk(p, bodyOff + 4, bodyOff + len, sub, md, depth + 1)) return false; md.sprites[id] = std::move(sub); break; }
      case 26: case 4: {
        Cmd c;
        if (code == 26) { c.flags = uint8_t(r.u8()); c.depth = uint16_t(r.u16()); if (c.flags & 2) c.id = uint16_t(r.u16()); if (c.flags & 4) c.m = r.matrix(); if (c.flags & 8) c.cx = r.cxform();
          if (c.flags & 16) r.u16();
          if (c.flags & 32) r.cstr();
          if (c.flags & 64) c.clip = uint16_t(r.u16()); }
        else { c.flags = 2 | 4; c.id = uint16_t(r.u16()); c.depth = uint16_t(r.u16()); c.m = r.matrix(); }
        if (r.bad) return false;
        fr.cmds.push_back(c); break; }
      case 28: case 5: { Cmd c; c.remove = true; if (code == 5) r.u16(); c.depth = uint16_t(r.u16()); if (r.bad) return false; fr.cmds.push_back(c); break; }
      case 12: { auto a = parseSwfActions(r.p, r.n); if (!a) return false; for (auto& x : *a) { if (x.op == 0x06 || x.op == 0x07) fr.acts.push_back({x.op, 0}); else if (x.op == 0x81 && x.length >= 2) fr.acts.push_back({x.op, uint16_t(r.p[x.offset] | r.p[x.offset + 1] << 8)}); } break; }
      default: break;   // sounds, fonts etc. do not occur in these movies
    }
  }
  (void)pendingLabel; (void)label;
  return depth > 0 ? false : true;
}
const Timeline* tlOf(const SwfMovieData& d, const Obj& o, bool root) { if (root) return &d.root; auto it = d.sprites.find(o.id); return it == d.sprites.end() ? nullptr : &it->second; }
void applyCmds(SwfMovieData& d, Obj& o, const Frame& f) {
  for (const Cmd& c : f.cmds) {
    if (c.remove) { o.dl.erase(c.depth); continue; }
    auto it = o.dl.find(c.depth);
    if (c.flags & 2) {
      Obj n; n.id = c.id; n.hasTl = d.sprites.count(c.id) > 0; n.clip = (c.flags & 64) ? c.clip : 0;
      if (it != o.dl.end() && (c.flags & 1)) { n.m = it->second.m; n.cx = it->second.cx; }
      if (c.flags & 4) n.m = c.m;
      if (c.flags & 8) n.cx = c.cx;
      if (it == o.dl.end() && o.dl.size() >= 2048) continue;
      o.dl[c.depth] = std::move(n);
    } else if (it != o.dl.end()) { if (c.flags & 4) it->second.m = c.m; if (c.flags & 8) it->second.cx = c.cx; }
  }
}
void enterFrame(SwfMovieData& d, Obj& o, const Timeline& tl, int f, int budget) {
  if (f < 0 || f >= int(tl.frames.size()) || budget <= 0) return;
  if (f <= o.frame) { o.dl.clear(); o.frame = -1; }
  for (int k = o.frame + 1; k <= f; k++) applyCmds(d, o, tl.frames[size_t(k)]);
  o.frame = f; int target = -1;
  for (const Act& a : tl.frames[size_t(f)].acts) { if (a.op == 0x06) o.playing = true; else if (a.op == 0x07) o.playing = false; else if (a.op == 0x81) target = a.arg; }
  if (target >= 0 && target != f) enterFrame(d, o, tl, target, budget - 1);
}
void step(SwfMovieData& d, Obj& o, bool root, int depth) {
  const Timeline* tl = tlOf(d, o, root); if (!tl || tl->frames.empty() || depth > 8) { o.fresh = false; return; }
  const int n = int(tl->frames.size());
  if (o.fresh) { o.fresh = false; enterFrame(d, o, *tl, 0, 16); }
  else if (o.playing) enterFrame(d, o, *tl, (o.frame + 1) % n, 16);
  for (auto& [dp, c] : o.dl) if (c.hasTl) step(d, c, false, depth + 1);
}
struct Canvas { int w, h; std::vector<float> px; Canvas(int w_, int h_) : w(w_), h(h_), px(size_t(w_) * h_ * 4, 0.f) {} };
struct Cr { double x; uint32_t l, r; bool up; };
void drawShape(const SwfMovieData& d, Canvas& cv, const Shape& sh, const Mat& tot, const CX& cx, const std::vector<float>* mask) {
  constexpr int NS = 4;
  if (sh.edges.empty()) return;
  std::vector<std::array<double, 4>> e; e.reserve(sh.edges.size());
  double minY = 1e18, maxY = -1e18;
  for (auto& ed : sh.edges) { double a, b, c, f; tot.apply(ed.x0, ed.y0, a, b); tot.apply(ed.x1, ed.y1, c, f); e.push_back({a, b, c, f}); minY = std::min({minY, b, f}); maxY = std::max({maxY, b, f}); }
  const int k0 = std::max(0, int(std::floor(minY * NS))), k1 = std::min(cv.h * NS - 1, int(std::ceil(maxY * NS)));
  if (k1 < k0) return;
  std::vector<std::vector<Cr>> rows(size_t(k1 - k0 + 1));
  for (size_t i = 0; i < e.size(); i++) {
    const auto& v = e[i]; const double ylo = std::min(v[1], v[3]), yhi = std::max(v[1], v[3]);
    int ka = std::max(k0, int(std::ceil(ylo * NS - 0.5))), kb = std::min(k1, int(std::ceil(yhi * NS - 0.5)) - 1);
    for (int k = ka; k <= kb; k++) { const double y = (k + 0.5) / NS; rows[size_t(k - k0)].push_back({v[0] + (y - v[1]) * (v[2] - v[0]) / (v[3] - v[1]), sh.edges[i].l, sh.edges[i].r, v[3] < v[1]}); }
  }
  std::vector<std::vector<float>> cov(sh.fills.size() + 1);
  std::vector<uint32_t> touched; std::vector<char> isTouched(sh.fills.size() + 1, 0);
  std::vector<std::pair<uint32_t, int>> count;
  auto addSpan = [&](std::vector<float>& c, double xa, double xb) {
    xa = std::max(xa, 0.0); xb = std::min(xb, double(cv.w)); if (xb <= xa) return;
    const int ia = int(xa), ib = int(xb);
    if (ia == ib) { c[size_t(ia)] += float((xb - xa) / NS); return; }
    c[size_t(ia)] += float((ia + 1 - xa) / NS); for (int i = ia + 1; i < ib; i++) c[size_t(i)] += 1.f / NS; if (ib < cv.w) c[size_t(ib)] += float((xb - ib) / NS);
  };
  std::vector<Mat> bmpM(sh.fills.size());
  Mat inv; const bool haveInv = tot.inverse(inv);
  for (size_t i = 0; i < sh.fills.size(); i++) if (sh.fills[i].type >= 0x40) { Mat fi; if (haveInv && sh.fills[i].m.inverse(fi)) bmpM[i] = inv.then(fi); else bmpM[i] = Mat{0, 0, 0, 0, 0, 0}; }
  for (int row = k0 / NS; row <= k1 / NS; row++) {
    for (int sub = 0; sub < NS; sub++) {
      const int k = row * NS + sub; if (k < k0 || k > k1) continue;
      auto& cr = rows[size_t(k - k0)]; if (cr.empty()) continue;
      std::sort(cr.begin(), cr.end(), [](const Cr& a, const Cr& b) { return a.x < b.x; });
      count.clear();
      auto bump = [&](uint32_t st, int dlt) { if (!st) return; for (auto& c : count) if (c.first == st) { c.second += dlt; return; } count.push_back({st, dlt}); };
      for (size_t i = 0; i < cr.size(); i++) {
        bump(cr[i].r, cr[i].up ? 1 : -1); bump(cr[i].l, cr[i].up ? -1 : 1);
        if (i + 1 < cr.size() && cr[i + 1].x > cr[i].x) for (auto& c : count) if (c.second != 0 && c.first <= sh.fills.size()) {
          if (cov[c.first].empty()) cov[c.first].assign(size_t(cv.w), 0.f);
          if (!isTouched[c.first]) { isTouched[c.first] = 1; touched.push_back(c.first); }
          addSpan(cov[c.first], cr[i].x, cr[i + 1].x);
        }
      }
    }
    std::sort(touched.begin(), touched.end());
    for (uint32_t st : touched) {
      const Fill& f = sh.fills[st - 1]; auto& c = cov[st];
      const Bitmap* bm = nullptr; if (f.type >= 0x40) { auto it = d.bitmaps.find(f.bitmap); if (it != d.bitmaps.end()) bm = &it->second; }
      for (int x = 0; x < cv.w; x++) {
        float a = std::min(c[size_t(x)], 1.f); if (a <= 0.f) continue; c[size_t(x)] = 0.f;
        if (mask) a *= (*mask)[size_t(row) * cv.w + x];
        float rgba[4];
        if (f.type == 0) { rgba[0] = (f.rgba & 255) / 255.f; rgba[1] = (f.rgba >> 8 & 255) / 255.f; rgba[2] = (f.rgba >> 16 & 255) / 255.f; rgba[3] = (f.rgba >> 24) / 255.f; }
        else if (bm) {
          const Mat& m = bmpM[st - 1]; double u, v; m.apply(x + 0.5, row + 0.5, u, v); u -= 0.5; v -= 0.5;
          const int x0 = int(std::floor(u)), y0 = int(std::floor(v)); const float fx = float(u - x0), fy = float(v - y0);
          auto at = [&](int xx, int yy, int ch) { xx = std::clamp(xx, 0, bm->w - 1); yy = std::clamp(yy, 0, bm->h - 1); return bm->px[(size_t(yy) * bm->w + xx) * 4 + size_t(ch)]; };
          float pm[4]; for (int ch = 0; ch < 4; ch++) pm[ch] = (at(x0, y0, ch) * (1 - fx) + at(x0 + 1, y0, ch) * fx) * (1 - fy) + (at(x0, y0 + 1, ch) * (1 - fx) + at(x0 + 1, y0 + 1, ch) * fx) * fy;
          const float al = pm[3]; for (int ch = 0; ch < 3; ch++) rgba[ch] = al > 0 ? pm[ch] / al : 0; rgba[3] = al;
        } else continue;
        for (int ch = 0; ch < 4; ch++) rgba[ch] = std::clamp(rgba[ch] * cx.m[ch] + cx.a[ch], 0.f, 1.f);
        const float sa = rgba[3] * a; float* dst = &cv.px[(size_t(row) * cv.w + x) * 4];
        for (int ch = 0; ch < 3; ch++) dst[ch] = rgba[ch] * sa + dst[ch] * (1 - sa);
        dst[3] = sa + dst[3] * (1 - sa);
      }
    }
    for (uint32_t st : touched) isTouched[st] = 0;
    touched.clear();
  }
}
void drawObj(const SwfMovieData& d, Canvas& cv, const Obj& o, const Mat& parent, const CX& pcx, const std::vector<float>* mask, int depth);
void drawList(const SwfMovieData& d, Canvas& cv, const Obj& o, const Mat& m, const CX& cx, const std::vector<float>* outer, int depth) {
  std::vector<float> mask; uint16_t until = 0;
  for (auto& [dp, c] : o.dl) {
    if (c.clip) { Canvas mc(cv.w, cv.h); drawObj(d, mc, c, m, CX(), outer, depth + 1); mask.assign(size_t(cv.w) * cv.h, 0.f); for (size_t i = 0; i < mask.size(); i++) mask[i] = mc.px[i * 4 + 3]; until = c.clip; continue; }
    if (until && dp > until) { until = 0; mask.clear(); }
    drawObj(d, cv, c, m, cx, until ? &mask : outer, depth + 1);
  }
}
void drawObj(const SwfMovieData& d, Canvas& cv, const Obj& o, const Mat& parent, const CX& pcx, const std::vector<float>* mask, int depth) {
  if (depth > 10) return;
  const Mat m = o.m.then(parent); const CX cx = o.cx.then(pcx);
  auto sh = d.shapes.find(o.id);
  if (sh != d.shapes.end()) { drawShape(d, cv, sh->second, m, cx, mask); return; }
  if (o.hasTl) drawList(d, cv, o, m, cx, mask, depth);
}
}
SwfMovie::SwfMovie(std::unique_ptr<SwfMovieData> d) : d_(std::move(d)) {}
SwfMovie::SwfMovie(SwfMovie&&) noexcept = default;
SwfMovie& SwfMovie::operator=(SwfMovie&&) noexcept = default;
SwfMovie::~SwfMovie() = default;
std::expected<SwfMovie, Err> SwfMovie::load(const uint8_t* p, size_t n) {
  auto info = parseSwfBytes(p, n); if (!info) return std::unexpected(info.error());
  auto d = std::make_unique<SwfMovieData>();
  d->x0 = info->xMin; d->y0 = info->yMin; d->w = std::max(1, int(std::lround((info->xMax - info->xMin) / 20.0))); d->h = std::max(1, int(std::lround((info->yMax - info->yMin) / 20.0))); d->fps = info->frameRate;
  if (d->w > 4096 || d->h > 4096) return std::unexpected(Err::Format);
  const size_t off = 8 + (5 + 4 * size_t(p[8] >> 3) + 7) / 8 + 4;
  if (!walk(p, off, info->fileLength, d->root, *d, 0)) return std::unexpected(Err::Format);
  return SwfMovie(std::move(d));
}
std::expected<SwfMovie, Err> SwfMovie::load(const IReadOnlySource& s) {
  if (s.size() > (16u << 20)) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(s.size()); auto r = s.readAt(0, b.data(), b.size()); if (!r) return std::unexpected(r.error()); if (*r != b.size()) return std::unexpected(Err::Io);
  return load(b.data(), b.size());
}
int SwfMovie::stageWidth() const { return d_->w; }
int SwfMovie::stageHeight() const { return d_->h; }
double SwfMovie::frameRate() const { return d_->fps; }
void SwfMovie::reset() { d_->rootObj = Obj(); d_->rootObj.hasTl = true; }
void SwfMovie::tick() { if (!d_->rootObj.hasTl) reset(); step(*d_, d_->rootObj, true, 0); }
bool SwfMovie::gotoLabel(const std::string& label, bool play) {
  auto it = d_->root.labels.find(label); if (it == d_->root.labels.end()) return false;
  if (!d_->rootObj.hasTl) reset();
  d_->rootObj.fresh = false; enterFrame(*d_, d_->rootObj, d_->root, it->second, 16);
  if (!play) d_->rootObj.playing = false; else if (d_->root.frames[size_t(d_->rootObj.frame)].acts.empty()) d_->rootObj.playing = true;
  for (auto& [dp, c] : d_->rootObj.dl) if (c.hasTl && c.fresh) step(*d_, c, false, 1);
  return true;
}
std::vector<std::string> SwfMovie::labels() const { std::vector<std::pair<int, std::string>> v; for (auto& [k, f] : d_->root.labels) v.emplace_back(f, k); std::sort(v.begin(), v.end()); std::vector<std::string> o; for (auto& x : v) o.push_back(x.second); return o; }
double SwfMovie::labelSeconds(const std::string& label) const {
  auto it = d_->root.labels.find(label); if (it == d_->root.labels.end() || d_->fps <= 0) return 0;
  int next = int(d_->root.frames.size()); for (auto& [k, f] : d_->root.labels) if (f > it->second && f < next) next = f;
  return (next - it->second) / d_->fps;
}
int SwfMovie::currentFrame() const { return d_->rootObj.frame; }
bool SwfMovie::playing() const { return d_->rootObj.playing; }
std::vector<uint8_t> SwfMovie::render(int w, int h, bool keepAlpha) const {
  Canvas cv(w, h);
  if (!keepAlpha) for (size_t i = 0; i < cv.px.size(); i += 4) { cv.px[i] = (d_->bg & 255) / 255.f; cv.px[i + 1] = (d_->bg >> 8 & 255) / 255.f; cv.px[i + 2] = (d_->bg >> 16 & 255) / 255.f; cv.px[i + 3] = 1.f; }
  const double sx = w / (d_->w * 20.0), sy = h / (d_->h * 20.0);
  const Mat base{sx, 0, 0, sy, -d_->x0 * sx, -d_->y0 * sy};
  drawList(*d_, cv, d_->rootObj, base, CX(), nullptr, 0);
  std::vector<uint8_t> out(cv.px.size());
  for (size_t i = 0; i < cv.px.size(); i += 4) { const float a = cv.px[i + 3]; for (int ch = 0; ch < 3; ch++) out[i + size_t(ch)] = uint8_t(std::lround(std::clamp(a > 0 ? cv.px[i + size_t(ch)] / a : 0.f, 0.f, 1.f) * 255)); out[i + 3] = uint8_t(std::lround(std::clamp(a, 0.f, 1.f) * 255)); }
  return out;
}
}
