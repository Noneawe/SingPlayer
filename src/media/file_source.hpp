#pragma once
#include "core/read_only_source.hpp"
#include <memory>
namespace kc {
// Regular file (ISO) or block device (/dev/sr*). Opened O_RDONLY only.
std::expected<std::unique_ptr<IReadOnlySource>, Err> openFileSource(const std::string& path);
}
