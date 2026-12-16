#include "media/file_source.hpp"
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <linux/fs.h>
#include <unistd.h>
#include <cerrno>
namespace kc {
namespace {
class FileSource final : public IReadOnlySource {
  int fd_; uint64_t size_; std::string path_;
public:
  FileSource(int fd, uint64_t sz, std::string p) : fd_(fd), size_(sz), path_(std::move(p)) {}
  ~FileSource() override { ::close(fd_); }
  uint64_t size() const override { return size_; }
  std::string identity() const override { return path_; }
  std::expected<size_t, Err> readAt(uint64_t off, void* dst, size_t len) const override {
    if (off > size_ || len > size_ - off) return std::unexpected(Err::OutOfRange);
    auto* p = static_cast<char*>(dst); size_t got = 0;
    while (got < len) {
      ssize_t n = ::pread(fd_, p + got, len - got, static_cast<off_t>(off + got));
      if (n < 0) { if (errno == EINTR) continue; return std::unexpected(Err::Io); }
      if (n == 0) break;
      got += static_cast<size_t>(n);
    }
    return got;
  }
};
}
std::expected<std::unique_ptr<IReadOnlySource>, Err> openFileSource(const std::string& path) {
  int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return std::unexpected(Err::Open);
  struct stat st{};
  if (::fstat(fd, &st) < 0) { ::close(fd); return std::unexpected(Err::Open); }
  uint64_t sz = 0;
  if (S_ISBLK(st.st_mode)) { if (::ioctl(fd, BLKGETSIZE64, &sz) < 0) { ::close(fd); return std::unexpected(Err::Open); } }
  else if (S_ISREG(st.st_mode)) sz = static_cast<uint64_t>(st.st_size);
  else { ::close(fd); return std::unexpected(Err::Open); }
  return std::make_unique<FileSource>(fd, sz, path);
}
}
