#include "media/tx2.hpp"
#include <algorithm>
#include <string_view>
namespace kc {
namespace {
// 4 bpp stored nibble index, low bit first, as a list of coordinate bits ('x3' = bit 3 of x). Found by smoothness search on
// the font atlases and checked by eye (docs/COMPATIBILITY.md). The token x2 also flips the stored bit of y1 and y2 (XOR),
// the one non-permutation term seen.
struct Layout { uint32_t w, h; std::string_view bits; };
constexpr Layout k4[] = {
  {128, 64,   "y1 x3 x4 x0 x1 x2 y4 y5 y0 y2 y3 x5 x6"},
  {256, 128,  "y1 x3 x4 x0 x1 x2 y4 y5 y6 y0 y2 y3 x5 x6 x7"},
  {256, 256,  "y1 x3 x4 x0 x1 x2 y4 y5 y6 x7 y0 y2 y3 x5 x6 y7"},   // by analogy with 512x256 minus x8; checked on SINGSTAR_80S font tx2
  {512, 256,  "y1 x3 x4 x0 x1 x2 y4 y5 y6 x7 y0 y2 y3 x5 x6 x8 y7"},
  {512, 512,  "y1 x3 x4 x0 x1 x2 y4 y5 y6 x7 x8 y0 y2 y3 x5 x6 y7 y8"},
  {1024, 512, "y1 x3 x4 x0 x1 x2 y4 y5 y6 x7 x8 y0 y2 y3 x5 x6 x9 y7 y8"},
};
uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
uint32_t pow2Up(uint32_t v) { uint32_t p = 1; while (p < v) p <<= 1; return p; }
int log2u(uint32_t v) { int n = 0; while ((1u << n) < v) n++; return n; }
// 8 bpp: y1 x3 x0 x1 x2 x4..x(nx-1) y0 y2..y(ny-1), x2 carrying y1/y2. Same result for all sizes with pw >= 64, ph >= 64 that were checked.
// 64-wide 8 bpp sheets (the effect textures) differ: "y0 x3 x0 x1 x2 x4 x5 y1..", with y0^y1^y2 also XORed into the x2 slot (search result, see docs).
std::string layout8narrow(int ny) {
  std::string s = "y0 x3 x0 x1 x2 x4 x5";
  for (int k = 1; k < ny; k++) s += " y" + std::to_string(k);
  return s;
}
std::string layout8(int nx, int ny) {
  std::string s = "y1 x3 x0 x1 x2";
  for (int k = 4; k < nx; k++) s += " x" + std::to_string(k);
  s += " y0";
  for (int k = 2; k < ny; k++) s += " y" + std::to_string(k);
  return s;
}
}  // namespace

std::vector<uint8_t> Tx2Image::rgba() const {
  std::vector<uint8_t> o(index.size() * 4);
  for (size_t i = 0; i < index.size(); i++) {
    const uint32_t c = palette[index[i]];
    o[4 * i] = uint8_t(c); o[4 * i + 1] = uint8_t(c >> 8); o[4 * i + 2] = uint8_t(c >> 16); o[4 * i + 3] = uint8_t(std::min<uint32_t>(255, (c >> 24) * 2));
  }
  return o;
}

std::expected<Tx2Image, Err> parseTx2(const IReadOnlySource& s) {
  constexpr uint64_t kMax = 1u << 21; constexpr size_t kPix = 0x100;
  const uint64_t sz = s.size();
  if (sz < kPix || sz > kMax) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(sz);
  auto r = s.readAt(0, b.data(), b.size());
  if (!r) return std::unexpected(r.error());
  if (*r != sz) return std::unexpected(Err::Io);
  if (b[0] != 'T' || b[1] != 'X' || b[2] != '2' || b[3] != 0) return std::unexpected(Err::Format);
  const uint32_t w = rd32(&b[12]) & 0x7fff, h = rd32(&b[12]) >> 16;
  if (!w || !h || w > 4096 || h > 4096) return std::unexpected(Err::Format);
  const uint32_t pw = pow2Up(w), ph = pow2Up(h);
  const uint64_t pixBytes = rd32(&b[64]), area = uint64_t(pw) * ph;
  // Format code at 0x44: 0x64 in the textures\anims sprite sheets (64 wide, own pixel order); other 64-wide sheets (particles) keep the common layout.
  const bool narrow = pw == 64 && b[0x44] == 0x64;
  int bpp = 0; std::string seq8; std::string_view bits;
  if (pixBytes == area / 2) { bpp = 4; for (auto& l : k4) if (l.w == pw && l.h == ph) bits = l.bits; }
  else if (pixBytes == area) { bpp = 8; if (pw >= 64 && ph >= 64) { seq8 = narrow ? layout8narrow(log2u(ph)) : layout8(log2u(pw), log2u(ph)); bits = seq8; } }
  else return std::unexpected(Err::Unsupported);
  if (bits.empty()) return std::unexpected(Err::Unsupported);
  // The block after the pixels starts with a small table whose second word is the palette's file offset (observed: 0x100 after the pixels in most
  // files, 0x80 in the 64x64 effect sheets). Use it when it points past the pixels and inside the file, else the common 0x100 distance.
  uint64_t palOff = kPix + pixBytes + 0x100; const uint64_t nPal = bpp == 4 ? 16 : 256;
  if (kPix + pixBytes + 8 <= sz) { const uint64_t p = rd32(&b[kPix + pixBytes + 4]); if (p >= kPix + pixBytes && p + 4 * 16 <= sz) palOff = p; }
  // Some 8 bpp files carry a palette shorter than 256 entries (file ends early): use what is there, the rest stays transparent black.
  if (kPix + pixBytes > sz || palOff + 4 * 16 > sz) return std::unexpected(Err::Format);
  const uint64_t havePal = std::min<uint64_t>(nPal, (sz - palOff) / 4);

  // Stored index = XOR of a mask per set coordinate bit.
  const bool narrow8 = bpp == 8 && narrow;   // found by search on the 64x64 effect sheets (docs/COMPATIBILITY.md)
  std::vector<uint32_t> xm(16, 0), ym(16, 0); int pos = 0;
  for (size_t i = 0; i < bits.size(); i += 3, pos++) {
    const int bit = bits[i + 1] - '0';
    (bits[i] == 'x' ? xm : ym)[bit] ^= 1u << pos;
    if (bits[i] == 'x' && bit == 2 && !narrow8) { ym[1] ^= 1u << pos; ym[2] ^= 1u << pos; }
  }
  if (narrow8) for (int k = 0; k < 3; k++) ym[k] ^= 1u << 4;   // narrow layout: the x2 slot (stored bit 4) also carries y0^y1^y2
  std::vector<uint32_t> mx(w, 0), my(h, 0);
  for (uint32_t x = 0; x < w; x++) for (int k = 0; k < 16; k++) if ((x >> k) & 1) mx[x] ^= xm[k];
  for (uint32_t y = 0; y < h; y++) for (int k = 0; k < 16; k++) if ((y >> k) & 1) my[y] ^= ym[k];

  Tx2Image img; img.width = w; img.height = h; img.bpp = bpp; img.index.resize(size_t(w) * h);
  for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) {
    const uint32_t n = my[y] ^ mx[x];                       // < pw*ph by construction of the masks
    const uint8_t v = b[kPix + (bpp == 4 ? n / 2 : n)];
    img.index[size_t(y) * w + x] = bpp == 8 ? v : (n & 1) ? v >> 4 : v & 15;
  }
  for (uint32_t i = 0; i < nPal; i++) {
    const uint32_t j = bpp == 8 ? (i & ~0x18u) | ((i & 8) << 1) | ((i & 16) >> 1) : i;   // CSM1 CLUT entry swizzle
    img.palette[i] = j < havePal ? rd32(&b[palOff + 4 * j]) : 0;
  }
  return img;
}
}  // namespace kc
