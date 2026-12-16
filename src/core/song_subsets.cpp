#include "core/song_subsets.hpp"
#include <cstdlib>
namespace kc {
namespace {
std::string_view attr(std::string_view tag, std::string_view key) {
  for (size_t pos = 0; (pos = tag.find(key, pos)) != std::string_view::npos; pos += key.size()) {
    if (pos == 0 || tag[pos - 1] != ' ' || pos + key.size() + 2 > tag.size() || tag[pos + key.size()] != '=' || tag[pos + key.size() + 1] != '"') continue;
    const size_t a = pos + key.size() + 2, b = tag.find('"', a); return b == std::string_view::npos ? std::string_view() : tag.substr(a, b - a);
  }
  return {};
}
}
std::expected<std::vector<SongSubset>, Err> parseSongSubsets(std::string_view s) {
  std::vector<SongSubset> out; size_t total = 0;
  for (size_t pos = 0; pos < s.size();) {
    const size_t lt = s.find('<', pos); if (lt == std::string_view::npos) break;
    const size_t gt = s.find('>', lt); if (gt == std::string_view::npos) return std::unexpected(Err::Format);
    const std::string_view tag = s.substr(lt, gt - lt); pos = gt + 1;
    if (tag.rfind("<SUBSET ", 0) == 0 || tag == "<SUBSET") { if (out.size() >= 4096) return std::unexpected(Err::Format); out.push_back({std::string(attr(tag, "Name")), {}}); }
    else if (tag.rfind("<SONG_REF ", 0) == 0) {
      const auto v = attr(tag, "ID"); if (out.empty() || v.empty() || v.size() > 9) return std::unexpected(Err::Format);
      char b[16]; v.copy(b, v.size()); b[v.size()] = 0; char* e; const unsigned long id = std::strtoul(b, &e, 10); if (*e) return std::unexpected(Err::Format);
      if (++total > 200000) return std::unexpected(Err::Format);
      out.back().ids.push_back(uint32_t(id));
    }
  }
  return out;
}
}
