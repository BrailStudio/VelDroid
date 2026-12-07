#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace veldroid::packages {

/// One entry as stored in the archive central directory.
struct ZipEntry {
    std::string name;
    std::uint64_t uncompressed_size = 0;
    std::uint16_t compression_method = 0;
    bool is_directory = false;
};

struct ZipDirectory {
    bool ok = false;
    std::string error;
    std::vector<ZipEntry> entries;
};

/// Reads the central directory of a ZIP archive without touching file data.
///
/// Only names and sizes are exposed; nothing is decompressed, extracted or
/// executed. Malformed, segmented (ZIP64) and oversized directories are
/// rejected with an explanation instead of being partially trusted.
[[nodiscard]] ZipDirectory read_zip_directory(const std::filesystem::path& path);

} // namespace veldroid::packages
