#pragma once
#include "core/read_only_source.hpp"
#include <vector>
namespace kc {
struct PkfEntry {
  std::string name;   // '\' separated path as stored, validated: printable ASCII, no "..", no leading '\', no drive
  uint64_t offset;    // absolute byte offset in the .pkf file
  uint32_t size;
  uint32_t tag;       // 4-byte field stored in front of the name; not a CRC-32/Adler-32 of the name, meaning unknown
};
struct PkfIndex { std::vector<PkfEntry> entries; uint64_t dataStart = 0; };
// Index of a PS3 "PACKAGE " .pkf file (observed on BCES01257: data.pkf, datahdd.pkf, datamem.pkf). Layout, all integers big-endian:
// 16-byte header ("PACKAGE ", two u32), 2 unknown bytes, then per entry: u32 tag, name NUL-terminated, u32 offset, u32 size. The index ends where the
// first entry's data begins; entries are contiguous and end at the end of the file. Metadata only: no payload is read. Anything else -> Format.
std::expected<PkfIndex, Err> parsePkf(const IReadOnlySource& src);
}
