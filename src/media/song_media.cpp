#include "media/song_media.hpp"
#include "media/file_source.hpp"
namespace kc {
std::unique_ptr<SubSource> SongMedia::eeEntry(const std::string& n, const std::string& ext) const {
  for (auto& e : eix_.entries) if (e.name == n && (ext.empty() || e.ext == ext)) return std::make_unique<SubSource>(*ee_, e.offset, e.size, e.name);
  return nullptr;
}
std::expected<std::unique_ptr<SongMedia>, Err> SongMedia::open(const std::string& path, std::string_view id) {
  std::unique_ptr<SongMedia> m(new SongMedia());
  auto d = openFileSource(path); if (!d) return std::unexpected(d.error());
  m->disc_ = std::move(*d);
  auto v = UdfVolume::open(*m->disc_); if (!v) return std::unexpected(v.error());
  m->vol_ = std::move(*v);
  auto ee = m->vol_->openFile("/Pack_EE.PAK"), vid = m->vol_->openFile("/Pak_IOP0.PAK");
  if (!ee) return std::unexpected(ee.error());
  if (!vid) return std::unexpected(vid.error());
  m->ee_ = std::move(*ee); m->vid_ = std::move(*vid);
  auto ei = parsePak(*m->ee_), vi = parsePak(*m->vid_);
  if (!ei) return std::unexpected(ei.error());
  if (!vi) return std::unexpected(vi.error());
  m->eix_ = std::move(*ei); m->vix_ = std::move(*vi);
  auto view = [&](const PakIndex& ix, const IReadOnlySource& pak, const std::string& n) -> std::unique_ptr<SubSource> {
    for (auto& e : ix.entries) if (e.name == n) return std::make_unique<SubSource>(pak, e.offset, e.size, e.name);
    return nullptr;
  };
  std::string sid(id);
  m->ipu_ = view(m->vix_, *m->vid_, sid + "\\movie");  m->mib_ = view(m->vix_, *m->vid_, sid + "\\music");
  m->idx_ = view(m->eix_, *m->ee_, "export\\" + sid + "\\movie"); m->mih_ = view(m->eix_, *m->ee_, "export\\" + sid + "\\music");
  if (!m->ipu_ || !m->mib_ || !m->idx_ || !m->mih_) return std::unexpected(Err::OutOfRange);
  return m;
}
std::expected<std::unique_ptr<SongMedia>, Err> SongMedia::openMenu(const std::string& path, std::string_view name) {
  std::unique_ptr<SongMedia> m(new SongMedia());
  auto d = openFileSource(path); if (!d) return std::unexpected(d.error());
  m->disc_ = std::move(*d);
  auto v = UdfVolume::open(*m->disc_); if (!v) return std::unexpected(v.error());
  m->vol_ = std::move(*v);
  auto ee = m->vol_->openFile("/Pack_EE.PAK"), vid = m->vol_->openFile("/Pak_IOPM.PAK");
  if (!ee) return std::unexpected(ee.error());
  if (!vid) return std::unexpected(vid.error());
  m->ee_ = std::move(*ee); m->vid_ = std::move(*vid);
  auto ei = parsePak(*m->ee_), vi = parsePak(*m->vid_);
  if (!ei) return std::unexpected(ei.error());
  if (!vi) return std::unexpected(vi.error());
  m->eix_ = std::move(*ei); m->vix_ = std::move(*vi);
  auto view = [&](const PakIndex& ix, const IReadOnlySource& pak, const std::string& n, const char* ext) -> std::unique_ptr<SubSource> {
    for (auto& e : ix.entries) if (e.name == n && e.ext == ext) return std::make_unique<SubSource>(pak, e.offset, e.size, e.name);
    return nullptr;
  };
  const std::string n = "export\\" + std::string(name);
  m->ipu_ = view(m->vix_, *m->vid_, n, "ipu"); m->mib_ = view(m->vix_, *m->vid_, n, "mib");
  m->idx_ = view(m->eix_, *m->ee_, n, "idx");  m->mih_ = view(m->eix_, *m->ee_, n, "mih");
  if (!m->ipu_ || !m->mib_ || !m->idx_ || !m->mih_) return std::unexpected(Err::OutOfRange);
  return m;
}
}
