#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::packages {

/// One entry as stored in the archive central directory.
struct ZipEntry {
    std::string name;
    std::uint64_t uncompressed_size = 0;
    std::uint64_t compressed_size = 0;
    std::uint64_t local_header_offset = 0;
    std::uint16_t compression_method = 0;
    bool is_directory = false;
};

struct ZipDirectory {
    bool ok = false;
    std::string error;
    std::vector<ZipEntry> entries;
};

/// One decompressed entry. `bytes` is capped by the requested limit.
struct ZipEntryData {
    bool ok = false;
    std::string error;
    std::vector<std::uint8_t> bytes;
};

/// Reads the central directory of a ZIP archive without touching file data.
///
/// Only names and sizes are exposed; nothing is decompressed, extracted or
/// executed. Malformed, segmented (ZIP64) and oversized directories are
/// rejected with an explanation instead of being partially trusted.
[[nodiscard]] ZipDirectory read_zip_directory(const std::filesystem::path& path);

/// Reads and decompresses a single entry. Supports stored and deflated entries,
/// rejects other methods and refuses to produce more than `max_bytes`. The
/// declared uncompressed size is checked before any decompression work, so a
/// hostile header cannot force a large allocation.
[[nodiscard]] ZipEntryData read_zip_entry(const std::filesystem::path& path,
                                          std::string_view entry_name,
                                          std::size_t max_bytes);

} // namespace veldroid::packages
