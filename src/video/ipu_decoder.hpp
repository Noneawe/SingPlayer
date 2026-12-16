#pragma once
#include "core/read_only_source.hpp"
#include "media/media_headers.hpp"
#include <memory>
#include <span>
namespace kc {
// Planar YUV 4:2:0, pointers valid until the next decode call on the same decoder.
struct VideoFrame { int width, height; const uint8_t* plane[3]; int stride[3]; };

// Decodes one SingStar IPU frame with libavcodec's "ipu" decoder. Input is the bytes of a frame as cut by the IDX
// offsets: the decoder needs the macroblock data followed directly by the 00 00 01 b0 end code, but the disc
// zero-pads frames before the end code, so the padding is stripped (see docs/COMPATIBILITY.md).
class IpuFrameDecoder {
public:
  static std::expected<std::unique_ptr<IpuFrameDecoder>, Err> create(int width, int height);
  ~IpuFrameDecoder();
  std::expected<VideoFrame, Err> decode(std::span<const uint8_t> frame);
private:
  struct Impl;
  IpuFrameDecoder();
  std::unique_ptr<Impl> p_;
};

// Random-access video: ipum file + IPUX index. Every frame is intra, so any frame can be decoded alone.
// The sources must outlive this object.
class IpuVideo {
public:
  static std::expected<std::unique_ptr<IpuVideo>, Err> open(const IReadOnlySource& ipu, const IReadOnlySource& idx);
  ~IpuVideo();
  uint32_t frames() const { return hdr_.frames; }
  int width() const { return hdr_.width; }
  int height() const { return hdr_.height; }
  static constexpr double fps() { return 25.0; }  // from the stock ffmpeg demuxer; PAL discs
  std::expected<VideoFrame, Err> decode(uint32_t index);
private:
  IpuVideo(const IReadOnlySource& s, IpuHeader h, IpuIndex x) : src_(s), hdr_(h), idx_(std::move(x)) {}
  const IReadOnlySource& src_; IpuHeader hdr_; IpuIndex idx_;
  std::unique_ptr<IpuFrameDecoder> dec_; std::vector<uint8_t> buf_;
};
}
