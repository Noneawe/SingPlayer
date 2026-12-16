#include "video/ipu_decoder.hpp"
#include <algorithm>
#include <cstring>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}
namespace kc {
namespace {
constexpr size_t kMaxFrameBytes = 8u << 20;
constexpr uint8_t kEnd[4] = {0, 0, 1, 0xb0};
}
struct IpuFrameDecoder::Impl {
  AVCodecContext* ctx = nullptr; AVPacket* pkt = nullptr; AVFrame* frm = nullptr; std::vector<uint8_t> tmp;
  int w = 0, h = 0; std::vector<uint8_t> out[3];  // unswizzled planes
  ~Impl() { av_frame_free(&frm); av_packet_free(&pkt); avcodec_free_context(&ctx); }
};
IpuFrameDecoder::IpuFrameDecoder() = default;
IpuFrameDecoder::~IpuFrameDecoder() = default;

std::expected<std::unique_ptr<IpuFrameDecoder>, Err> IpuFrameDecoder::create(int w, int h) {
  if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || w % 16 || h % 16) return std::unexpected(Err::Format);
  const AVCodec* c = avcodec_find_decoder(AV_CODEC_ID_IPU);
  if (!c) return std::unexpected(Err::Unsupported);
  std::unique_ptr<IpuFrameDecoder> d(new IpuFrameDecoder());
  d->p_ = std::make_unique<Impl>();
  auto& m = *d->p_;
  m.ctx = avcodec_alloc_context3(c); m.pkt = av_packet_alloc(); m.frm = av_frame_alloc();
  if (!m.ctx || !m.pkt || !m.frm) return std::unexpected(Err::Io);
  m.ctx->width = w; m.ctx->height = h; m.w = w; m.h = h;
  m.out[0].resize(size_t(w) * h); m.out[1].resize(size_t(w) / 2 * (h / 2)); m.out[2].resize(size_t(w) / 2 * (h / 2));
  if (avcodec_open2(m.ctx, c, nullptr) < 0) return std::unexpected(Err::Unsupported);
  return d;
}

std::expected<VideoFrame, Err> IpuFrameDecoder::decode(std::span<const uint8_t> f) {
  auto& m = *p_;
  if (f.size() < 4 || f.size() > kMaxFrameBytes) return std::unexpected(Err::Format);
  size_t e = 0;
  while (e + 4 <= f.size() && std::memcmp(&f[e], kEnd, 4) != 0) e++;
  if (e + 4 > f.size()) return std::unexpected(Err::Format);
  size_t pad = 0;
  while (pad < e && f[e - 1 - pad] == 0) pad++;
  for (size_t keep : {size_t{0}, size_t{1}}) {  // the last data byte can legitimately be 0x00
    if (keep > pad) break;
    size_t body = e - pad + keep;
    m.tmp.assign(f.begin(), f.begin() + body);
    m.tmp.insert(m.tmp.end(), kEnd, kEnd + 4);
    if (av_new_packet(m.pkt, static_cast<int>(m.tmp.size())) < 0) return std::unexpected(Err::Io);
    std::memcpy(m.pkt->data, m.tmp.data(), m.tmp.size());
    int r = avcodec_send_packet(m.ctx, m.pkt);
    av_packet_unref(m.pkt);
    if (r < 0) continue;
    av_frame_unref(m.frm);
    if (avcodec_receive_frame(m.ctx, m.frm) < 0) continue;
    if (m.frm->width != m.w || m.frm->height != m.h) return std::unexpected(Err::Format);
    // SingStar stores macroblocks in column-major order (21 per column for 640x336); the decoder placed them row-major.
    const int mbx = m.w / 16, mby = m.h / 16;
    for (int sidx = 0; sidx < mbx * mby; sidx++) {
      const int sr = sidx / mbx, sc = sidx % mbx, dr = sidx % mby, dc = sidx / mby;
      for (int p = 0; p < 3; p++) {
        const int t = p ? 8 : 16, stride = p ? m.w / 2 : m.w;
        for (int y = 0; y < t; y++)
          std::memcpy(&m.out[p][size_t(dr * t + y) * stride + size_t(dc) * t], m.frm->data[p] + size_t(sr * t + y) * m.frm->linesize[p] + size_t(sc) * t, t);
      }
    }
    VideoFrame v{m.w, m.h, {m.out[0].data(), m.out[1].data(), m.out[2].data()}, {m.w, m.w / 2, m.w / 2}};
    return v;
  }
  return std::unexpected(Err::Format);
}

IpuVideo::~IpuVideo() = default;

std::expected<std::unique_ptr<IpuVideo>, Err> IpuVideo::open(const IReadOnlySource& ipu, const IReadOnlySource& idx) {
  auto h = parseIpuHeader(ipu); if (!h) return std::unexpected(h.error());
  auto x = parseIpuIndex(idx); if (!x) return std::unexpected(x.error());
  if (h->frames != x->frames || x->offsets[0] < 16 || x->offsets.back() >= ipu.size()) return std::unexpected(Err::Format);
  auto d = IpuFrameDecoder::create(h->width, h->height); if (!d) return std::unexpected(d.error());
  std::unique_ptr<IpuVideo> v(new IpuVideo(ipu, *h, std::move(*x)));
  v->dec_ = std::move(*d);
  return v;
}

std::expected<VideoFrame, Err> IpuVideo::decode(uint32_t i) {
  if (i >= hdr_.frames) return std::unexpected(Err::OutOfRange);
  uint64_t b = idx_.offsets[i], e = i + 1 < hdr_.frames ? idx_.offsets[i + 1] : src_.size();
  if (e <= b || e - b > kMaxFrameBytes) return std::unexpected(Err::Format);
  buf_.resize(e - b);
  auto r = src_.readAt(b, buf_.data(), buf_.size());
  if (!r) return std::unexpected(r.error());
  if (*r != buf_.size()) return std::unexpected(Err::Io);
  return dec_->decode(buf_);
}
}
