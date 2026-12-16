#pragma once
#include "core/read_only_source.hpp"
#include <expected>
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace kc {
// Software player for the disc's Flash 4 menu movies (FWS, no sound/text/gradients/buttons - see docs/COMPATIBILITY.md).
// Everything lives in RAM; nothing is written anywhere. Lines (stroke styles) are parsed but not drawn.
struct SwfMovieData;
class SwfMovie {
public:
  static std::expected<SwfMovie, Err> load(const uint8_t* p, size_t n);
  static std::expected<SwfMovie, Err> load(const IReadOnlySource& s);
  SwfMovie(SwfMovie&&) noexcept; SwfMovie& operator=(SwfMovie&&) noexcept; ~SwfMovie();
  int stageWidth() const; int stageHeight() const;          // pixels
  double frameRate() const;
  void reset();                                              // back to frame 0 with an empty display list
  void tick();                                               // advance the root and all sprites by one frame
  bool gotoLabel(const std::string& label, bool play);       // root timeline; false when the label does not exist
  std::vector<std::string> labels() const;                   // root frame labels
  double labelSeconds(const std::string& label) const;      // length of a label's span (up to the next label or the end of the timeline); 0 if unknown
  int currentFrame() const;
  bool playing() const;
  // Draw the current state scaled to w x h; returns straight-alpha RGBA8 over the movie background colour (opaque) or transparent if keepAlpha.
  std::vector<uint8_t> render(int w, int h, bool keepAlpha = false) const;
private:
  explicit SwfMovie(std::unique_ptr<SwfMovieData> d);
  std::unique_ptr<SwfMovieData> d_;
};
}
