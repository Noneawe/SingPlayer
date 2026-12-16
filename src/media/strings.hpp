#pragma once
#include "core/read_only_source.hpp"
#include <string>
#include <vector>
namespace kc {
// Game string tables (`strings\common\<area>\<language>` and `strings\skuspecific\...` in Pack_EE, ext "txt"):
// UTF-16LE, no BOM, one string per line (LF, a trailing CR is dropped). The line number is the string id.
// Returned as UTF-8; invalid UTF-16 (lone surrogates) becomes U+FFFD. Held in RAM only, never persisted.
struct StringIds;
struct StringTable {
  std::vector<std::string> lines;
  // Text of id `name`, or nullptr if unknown. Only valid while line number == id, i.e. lines == ids + 1 (a trailing empty line):
  // a string with an embedded newline (perform/polish ids 19 and 20) shifts every later id, and the txt alone cannot say where.
  const std::string* byId(const StringIds& ids, const std::string& name) const;
};
std::expected<StringTable, Err> parseStrings(const IReadOnlySource& s);
// Same decoder for already-loaded bytes (used by tests).
std::expected<StringTable, Err> parseStringsBytes(const uint8_t* p, size_t n);
// `ids` file next to each language set: ASCII, lines `NAME = number`; other lines (headers, comments, blanks) are ignored.
// Maps an id name to a line number of the language files (checked below: every number is a valid line). First name wins in find().
struct StringIds { std::vector<std::pair<std::string, uint32_t>> items; const uint32_t* find(const std::string& name) const; };
std::expected<StringIds, Err> parseStringIds(const IReadOnlySource& s);
std::expected<StringIds, Err> parseStringIdsBytes(const uint8_t* p, size_t n);
}
