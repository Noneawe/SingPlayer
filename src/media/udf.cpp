#include "media/udf.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
namespace kc {
namespace {
constexpr uint32_t BS = 2048;
constexpr size_t kMaxDir = 16u << 20, kMaxExtents = 1u << 16, kMaxVdsSectors = 256, kMaxPath = 4096;

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t* p) { return u16(p) | (static_cast<uint32_t>(u16(p + 2)) << 16); }
uint64_t u64(const uint8_t* p) { return u32(p) | (static_cast<uint64_t>(u32(p + 4)) << 32); }

// Returns tag id, or 0 if checksum fails.
uint16_t tagId(const uint8_t* b) {
  uint8_t sum = 0;
  for (int i = 0; i < 16; i++) if (i != 4) sum = static_cast<uint8_t>(sum + b[i]);
  return sum == b[4] ? u16(b) : 0;
}

struct Extent { uint64_t logical, phys; uint32_t len; bool recorded; };
struct Icb { uint32_t lbn; uint16_t part; };
struct FileInfo {
  bool isDir = false, embedded = false;
  uint64_t size = 0;
  std::vector<uint8_t> inl;
  std::vector<Extent> ext;
};
struct Child { std::string name; bool isDir; Icb icb; };

std::expected<size_t, Err> readFile(const IReadOnlySource& src, const FileInfo& f, uint64_t off, void* dst, size_t len) {
  if (off > f.size || len > f.size - off) return std::unexpected(Err::OutOfRange);
  auto* out = static_cast<uint8_t*>(dst);
  if (f.embedded) { if (len) std::memcpy(out, f.inl.data() + off, len); return len; }
  size_t done = 0;
  while (done < len) {
    uint64_t pos = off + done;
    auto it = std::upper_bound(f.ext.begin(), f.ext.end(), pos, [](uint64_t v, const Extent& e) { return v < e.logical; });
    if (it == f.ext.begin()) return std::unexpected(Err::Format);
    --it;
    uint64_t in = pos - it->logical;
    if (in >= it->len) return std::unexpected(Err::Format);
    size_t n = static_cast<size_t>(std::min<uint64_t>(len - done, it->len - in));
    if (it->recorded) {
      auto r = src.readAt(it->phys + in, out + done, n);
      if (!r) return r;
      done += *r;
      if (*r < n) return done;
    } else { std::memset(out + done, 0, n); done += n; }
  }
  return done;
}

std::expected<std::string, Err> decodeName(const uint8_t* p, size_t n) {
  std::string s;
  if (n == 0) return s;
  auto put = [&](uint32_t c) {
    if (c < 0x80) s += static_cast<char>(c);
    else if (c < 0x800) { s += static_cast<char>(0xC0 | c >> 6); s += static_cast<char>(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { s += static_cast<char>(0xE0 | c >> 12); s += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); s += static_cast<char>(0x80 | (c & 0x3F)); }
    else { s += static_cast<char>(0xF0 | c >> 18); s += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); s += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); s += static_cast<char>(0x80 | (c & 0x3F)); }
  };
  if (p[0] == 8) { for (size_t i = 1; i < n; i++) put(p[i]); }
  else if (p[0] == 16) {
    if ((n - 1) % 2) return std::unexpected(Err::Format);
    for (size_t i = 1; i < n; i += 2) {
      uint32_t c = static_cast<uint32_t>(p[i] << 8 | p[i + 1]);
      if (c >= 0xD800 && c < 0xDC00 && i + 3 < n + 0) {
        uint32_t d = static_cast<uint32_t>(p[i + 2] << 8 | p[i + 3]);
        if (d < 0xDC00 || d > 0xDFFF) return std::unexpected(Err::Format);
        c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i += 2;
      } else if (c >= 0xD800 && c <= 0xDFFF) return std::unexpected(Err::Format);
      put(c);
    }
  } else return std::unexpected(Err::Format);
  // Hostile names (separators, NUL, dot entries) are rejected, never sanitised.
  if (s.find('/') != std::string::npos || s.find('\0') != std::string::npos || s == "." || s == "..") return std::unexpected(Err::Format);
  return s;
}

class UdfFile final : public IReadOnlySource {
  const IReadOnlySource& src_; FileInfo f_; std::string path_;
public:
  UdfFile(const IReadOnlySource& s, FileInfo f, std::string p) : src_(s), f_(std::move(f)), path_(std::move(p)) {}
  uint64_t size() const override { return f_.size; }
  std::string identity() const override { return src_.identity() + ":" + path_; }
  std::expected<size_t, Err> readAt(uint64_t off, void* dst, size_t len) const override { return readFile(src_, f_, off, dst, len); }
};
}  // namespace

struct UdfVolume::Impl {
  const IReadOnlySource& src;
  std::map<uint16_t, uint64_t> partStart;  // partition number -> first sector
  std::vector<uint16_t> maps;              // partition reference -> partition number
  Icb root{};
  explicit Impl(const IReadOnlySource& s) : src(s) {}

  std::expected<uint64_t, Err> phys(uint16_t ref, uint32_t lbn) const {
    if (ref >= maps.size()) return std::unexpected(Err::Format);
    return (partStart.at(maps[ref]) + lbn) * BS;
  }
  std::expected<void, Err> readExact(uint64_t off, void* dst, size_t n) const {
    auto r = src.readAt(off, dst, n);
    if (!r) return std::unexpected(r.error());
    return *r == n ? std::expected<void, Err>{} : std::unexpected(Err::Io);
  }

  // Append extents from an allocation-descriptor area; follows next-extent chains.
  std::expected<void, Err> collect(const uint8_t* p, size_t n, int type, uint16_t part, std::vector<Extent>& ex, uint64_t& pos) const {
    if (type > 1) return std::unexpected(Err::Unsupported);
    const size_t step = type == 0 ? 8 : 16;
    std::vector<uint8_t> cont;
    for (int hops = 0;;) {
      bool again = false;
      for (size_t o = 0; o + step <= n; o += step) {
        uint32_t l = u32(p + o), kind = l >> 30, len = l & 0x3FFFFFFF, lbn = u32(p + o + 4);
        if (len == 0) return {};
        uint16_t ref = type == 1 ? u16(p + o + 8) : part;
        auto ph = phys(ref, lbn);
        if (!ph) return std::unexpected(ph.error());
        if (kind == 3) {
          if (++hops > 64 || len < 24 || len > 16 * BS) return std::unexpected(Err::Format);
          std::vector<uint8_t> tmp(len);
          if (auto r = readExact(*ph, tmp.data(), len); !r) return r;
          if (tagId(tmp.data()) != 258) return std::unexpected(Err::Format);
          uint32_t lad = u32(tmp.data() + 20);
          cont = std::move(tmp);
          p = cont.data() + 24; n = std::min<size_t>(lad, cont.size() - 24);
          again = true; break;
        }
        if (ex.size() >= kMaxExtents) return std::unexpected(Err::Format);
        ex.push_back({pos, *ph, len, kind == 0});
        pos += len;
      }
      if (!again) return {};
    }
  }

  std::expected<FileInfo, Err> loadFile(Icb icb) const {
    auto ph = phys(icb.part, icb.lbn);
    if (!ph) return std::unexpected(ph.error());
    std::array<uint8_t, BS> b;
    if (auto r = readExact(*ph, b.data(), BS); !r) return std::unexpected(r.error());
    uint16_t id = tagId(b.data());
    if (id != 261 && id != 266) return std::unexpected(id ? Err::Unsupported : Err::Format);
    bool ext = id == 266;
    size_t hdr = ext ? 216 : 176, lea = u32(&b[ext ? 208 : 168]), lad = u32(&b[ext ? 212 : 172]);
    if (lea > BS || lad > BS || hdr + lea + lad > BS) return std::unexpected(Err::Format);
    FileInfo f;
    f.isDir = b[27] == 4;
    f.size = u64(&b[56]);
    int type = u16(&b[34]) & 7;
    const uint8_t* ads = &b[hdr + lea];
    if (type == 2) {
      if (f.size > lad) return std::unexpected(Err::Format);
      f.embedded = true;
      f.inl.assign(ads, ads + f.size);
    } else {
      uint64_t pos = 0;
      // Mastering quirk seen on real PS2 discs: one short_ad whose full 32-bit length is the
      // file size (>= 1 GiB), so the 2 type bits are part of the value. Accept only that exact shape.
      if (type == 0 && lad == 8 && f.size >= (1u << 30) && f.size <= UINT32_MAX && u32(ads) == f.size) {
        auto ph = phys(icb.part, u32(ads + 4));
        if (!ph) return std::unexpected(ph.error());
        f.ext.push_back({0, *ph, static_cast<uint32_t>(f.size), true});
        pos = f.size;
      } else if (auto r = collect(ads, lad, type, icb.part, f.ext, pos); !r) return std::unexpected(r.error());
      if (f.size > pos) return std::unexpected(Err::Format);
    }
    return f;
  }

  std::expected<std::vector<Child>, Err> children(Icb dir) const {
    auto f = loadFile(dir);
    if (!f) return std::unexpected(f.error());
    if (!f->isDir) return std::unexpected(Err::Format);
    if (f->size > kMaxDir) return std::unexpected(Err::Format);
    std::vector<uint8_t> d(f->size);
    if (auto r = readFile(src, *f, 0, d.data(), d.size()); !r) return std::unexpected(r.error());
    else if (*r != d.size()) return std::unexpected(Err::Io);
    std::vector<Child> out;
    for (size_t o = 0; o + 38 <= d.size();) {
      const uint8_t* b = &d[o];
      if (tagId(b) != 257) return std::unexpected(Err::Format);
      uint8_t chars = b[18], lfi = b[19];
      size_t liu = u16(b + 36), total = (38 + liu + lfi + 3) & ~size_t{3};
      if (o + total > d.size()) return std::unexpected(Err::Format);
      if (!(chars & 0x0C) && lfi) {  // skip parent (8) and deleted (4)
        auto name = decodeName(b + 38 + liu, lfi);
        if (!name) return std::unexpected(name.error());
        out.push_back({std::move(*name), (chars & 2) != 0, {u32(b + 24), u16(b + 28)}});
      }
      o += total;
    }
    return out;
  }

  struct Found { Icb icb; bool isDir; };
  std::expected<Found, Err> resolve(std::string_view path) const {
    if (path.size() > kMaxPath) return std::unexpected(Err::Format);
    Found cur{root, true};
    size_t i = 0;
    while (i < path.size()) {
      size_t j = path.find('/', i);
      if (j == std::string_view::npos) j = path.size();
      std::string_view comp = path.substr(i, j - i);
      i = j + 1;
      if (comp.empty()) continue;
      if (comp == "." || comp == "..") return std::unexpected(Err::Format);
      if (!cur.isDir) return std::unexpected(Err::OutOfRange);
      auto kids = children(cur.icb);
      if (!kids) return std::unexpected(kids.error());
      auto it = std::find_if(kids->begin(), kids->end(), [&](const Child& c) { return c.name == comp; });
      if (it == kids->end()) return std::unexpected(Err::OutOfRange);
      cur = {it->icb, it->isDir};
    }
    return cur;
  }

  std::expected<void, Err> parseVds(uint32_t len, uint32_t loc, Icb& fsd) {
    std::map<uint16_t, std::pair<uint32_t, uint64_t>> pds;  // part -> (seq, start)
    uint32_t lvdSeq = 0; bool haveLvd = false;
    size_t n = std::min<size_t>(len / BS, kMaxVdsSectors);
    std::array<uint8_t, BS> b;
    for (size_t i = 0; i < n; i++) {
      if (auto r = readExact((static_cast<uint64_t>(loc) + i) * BS, b.data(), BS); !r) return r;
      uint16_t id = tagId(b.data());
      if (id == 8) break;
      if (id == 5) {
        uint16_t num = u16(&b[22]); uint32_t seq = u32(&b[16]);
        auto it = pds.find(num);
        if (it == pds.end() || seq >= it->second.first) pds[num] = {seq, u32(&b[188])};
      } else if (id == 6) {
        uint32_t seq = u32(&b[16]);
        if (haveLvd && seq < lvdSeq) continue;
        if (u32(&b[212]) != BS) return std::unexpected(Err::Unsupported);
        uint32_t mlen = u32(&b[264]), nmaps = u32(&b[268]);
        if (mlen > BS - 440 || nmaps > mlen) return std::unexpected(Err::Format);
        std::vector<uint16_t> m;
        size_t o = 440;
        for (uint32_t k = 0; k < nmaps; k++) {
          if (o + 6 > 440 + mlen) return std::unexpected(Err::Format);
          if (b[o] != 1 || b[o + 1] != 6) return std::unexpected(Err::Unsupported);  // virtual/sparable/metadata
          m.push_back(u16(&b[o + 4])); o += 6;
        }
        maps = std::move(m); haveLvd = true; lvdSeq = seq;
        fsd = {u32(&b[252]), u16(&b[256])};
      }
    }
    if (!haveLvd || maps.empty()) return std::unexpected(Err::Format);
    partStart.clear();
    for (auto& [num, v] : pds) partStart[num] = v.second;
    for (uint16_t num : maps) if (!partStart.count(num)) return std::unexpected(Err::Format);
    return {};
  }
};

UdfVolume::UdfVolume() = default;
UdfVolume::~UdfVolume() = default;

std::expected<std::unique_ptr<UdfVolume>, Err> UdfVolume::open(const IReadOnlySource& src) {
  std::unique_ptr<UdfVolume> v(new UdfVolume());
  v->p_ = std::make_unique<Impl>(src);
  Impl& m = *v->p_;
  std::array<uint8_t, BS> b;
  if (src.size() < 257ull * BS) return std::unexpected(Err::Format);
  if (auto r = m.readExact(256ull * BS, b.data(), BS); !r) return std::unexpected(r.error());
  if (tagId(b.data()) != 2) return std::unexpected(Err::Format);
  Icb fsd{};
  std::expected<void, Err> r = m.parseVds(u32(&b[16]), u32(&b[20]), fsd);  // main sequence
  if (!r) r = m.parseVds(u32(&b[24]), u32(&b[28]), fsd);                   // reserve sequence
  if (!r) return std::unexpected(r.error());
  auto ph = m.phys(fsd.part, fsd.lbn);
  if (!ph) return std::unexpected(ph.error());
  if (auto rr = m.readExact(*ph, b.data(), BS); !rr) return std::unexpected(rr.error());
  if (tagId(b.data()) != 256) return std::unexpected(Err::Format);
  m.root = {u32(&b[404]), u16(&b[408])};
  return v;
}

std::expected<std::vector<UdfEntry>, Err> UdfVolume::list(std::string_view path) const {
  auto f = p_->resolve(path);
  if (!f) return std::unexpected(f.error());
  auto kids = p_->children(f->icb);
  if (!kids) return std::unexpected(kids.error());
  std::vector<UdfEntry> out;
  for (auto& c : *kids) {
    auto fi = p_->loadFile(c.icb);
    if (!fi) return std::unexpected(fi.error());
    out.push_back({c.name, c.isDir, fi->size});
  }
  return out;
}

std::expected<std::unique_ptr<IReadOnlySource>, Err> UdfVolume::openFile(std::string_view path) const {
  auto f = p_->resolve(path);
  if (!f) return std::unexpected(f.error());
  if (f->isDir) return std::unexpected(Err::Format);
  auto fi = p_->loadFile(f->icb);
  if (!fi) return std::unexpected(fi.error());
  return std::make_unique<UdfFile>(p_->src, std::move(*fi), std::string(path));
}
}  // namespace kc
