#pragma once
#include "core/read_only_source.hpp"
#include <vector>
namespace kc {
struct PakEntry {
  std::string name;      // full name rebuilt from the shared-prefix coding, '\' separated, no extension
  std::string ext;       // from the archive's extension table
  uint64_t offset;       // byte offset in the PAK (start sector * 2048)
  uint32_t size;         // bytes
  uint32_t hash;         // checksum field, only present in "SceeWhPC" archives (0 otherwise); algorithm unverified
  uint16_t attr;         // attr bytes 2..3, meaning unknown
};
struct PakIndex {
  std::string magic, stamp;
  uint32_t field1c = 0;  // meaning unknown
  bool hasHash = false;
  std::vector<std::string> exts;
  std::vector<PakEntry> entries;
};
// Parses the index of a "SceeWhPk"/"SceeWhPC" archive from the first 4 MiB. Metadata only: no payload is read.
// Layout is inferred from SCES_550.61 (see docs/COMPATIBILITY.md); anything else yields Format/Unsupported.
std::expected<PakIndex, Err> parsePak(const IReadOnlySource& src);
}
