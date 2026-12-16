#pragma once
#include "media/media_headers.hpp"
#include "media/pak.hpp"
#include "media/substream.hpp"
#include "media/udf.hpp"
#include <memory>
#include <string_view>
namespace kc {
// Read-only views of one song's media on a SingStar PS2 disc: movie (ipu+idx) and music (mib+mih).
// Owns the source chain; nothing is copied. Paths follow SCES_550.61 (Pak_IOP0 / Pack_EE) - other editions need a capability check.
class SongMedia {
public:
  static std::expected<std::unique_ptr<SongMedia>, Err> open(const std::string& sourcePath, std::string_view id);
  // Menu movie with its own soundtrack (e.g. "gameintro", "credits", "localintro"): ipu+mib from Pak_IOPM, idx+mih from Pack_EE, matched by name AND extension.
  static std::expected<std::unique_ptr<SongMedia>, Err> openMenu(const std::string& sourcePath, std::string_view name);
  const IReadOnlySource& ipu() const { return *ipu_; }
  const IReadOnlySource& idx() const { return *idx_; }
  const IReadOnlySource& mib() const { return *mib_; }
  const IReadOnlySource& mih() const { return *mih_; }
  // Any other Pack_EE entry of this disc by its rebuilt name, e.g. "export\\22376\\melody_5". nullptr if absent.
  const PakIndex& eeIndex() const { return eix_; }
  std::unique_ptr<SubSource> eeEntry(const std::string& name, const std::string& ext = {}) const;   // ext empty = first match by name
private:
  SongMedia() = default;
  std::unique_ptr<IReadOnlySource> disc_, ee_, vid_;
  std::unique_ptr<UdfVolume> vol_;
  PakIndex eix_, vix_;
  std::unique_ptr<SubSource> ipu_, idx_, mib_, mih_;
};
}
