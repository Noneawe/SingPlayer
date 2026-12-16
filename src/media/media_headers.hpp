#pragma once
#include "core/read_only_source.hpp"
#include <vector>
namespace kc {
// "ipum" video container header (16 bytes). Payload (IPU macroblock stream) is not touched here.
struct IpuHeader { uint32_t payloadSize; uint16_t width, height; uint32_t frames; };
// "IPUX" frame index: 20-byte header followed by one u32 byte offset (into the ipum file) per frame.
struct IpuIndex { uint32_t headerSize, payloadSize, version, frames; std::vector<uint32_t> offsets; };
// 64-byte MIH header describing the interleaved ADPCM stream (.mib). Field meanings inferred, see COMPATIBILITY.md.
struct MihHeader {
  uint32_t headerSize, unknown04, channels, sampleRate, blockBytes, blocksPerChannel;
  uint32_t channelMap[4];
};
std::expected<IpuHeader, Err> parseIpuHeader(const IReadOnlySource& ipu);
std::expected<IpuIndex, Err> parseIpuIndex(const IReadOnlySource& idx);
std::expected<MihHeader, Err> parseMih(const IReadOnlySource& mih);
}
