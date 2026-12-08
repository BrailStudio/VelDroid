#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace veldroid::core {

/// Writes `content` to a temporary file next to `destination`, flushes it to
/// disk, then atomically replaces `destination`.
///
/// A failed write leaves the previous destination file untouched and removes the
/// temporary file. This is the only supported way to persist a VelDroid record:
/// a plain truncate-and-write can leave a zero-length file after a crash.
[[nodiscard]] bool write_file_atomically(const std::filesystem::path& destination,
                                         std::string_view content, std::string& error);

/// Reads one small text file, rejecting anything larger than `max_bytes` before
/// reading it into memory.
[[nodiscard]] bool read_small_file(const std::filesystem::path& path, std::size_t max_bytes,
                                   std::string& out, std::string& error);

} // namespace veldroid::core
