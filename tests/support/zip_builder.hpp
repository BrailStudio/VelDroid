#pragma once

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace veldroid::test {

struct ZipFixtureEntry {
    std::string name;
    std::uint32_t uncompressed_size = 0;
};

inline void append_u16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
}

inline void append_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
}

/// Builds a minimal, stored (uncompressed) ZIP archive with no payload bytes.
/// The central directory is real, so the parser under test reads it exactly the
/// way it would read a product APK.
inline std::vector<std::uint8_t> build_zip(const std::vector<ZipFixtureEntry>& entries) {
    std::vector<std::uint8_t> out;
    std::vector<std::uint32_t> local_offsets;
    local_offsets.reserve(entries.size());

    for (const auto& entry : entries) {
        local_offsets.push_back(static_cast<std::uint32_t>(out.size()));
        append_u32(out, 0x04034B50U);
        append_u16(out, 20);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u32(out, 0);
        append_u32(out, 0);
        append_u32(out, entry.uncompressed_size);
        append_u16(out, static_cast<std::uint16_t>(entry.name.size()));
        append_u16(out, 0);
        out.insert(out.end(), entry.name.begin(), entry.name.end());
    }

    const auto directory_offset = static_cast<std::uint32_t>(out.size());
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const auto& entry = entries[index];
        append_u32(out, 0x02014B50U);
        append_u16(out, 20);
        append_u16(out, 20);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u32(out, 0);
        append_u32(out, 0);
        append_u32(out, entry.uncompressed_size);
        append_u16(out, static_cast<std::uint16_t>(entry.name.size()));
        append_u16(out, 0);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u32(out, 0);
        append_u32(out, local_offsets[index]);
        out.insert(out.end(), entry.name.begin(), entry.name.end());
    }

    const auto directory_size =
        static_cast<std::uint32_t>(out.size()) - directory_offset;
    append_u32(out, 0x06054B50U);
    append_u16(out, 0);
    append_u16(out, 0);
    append_u16(out, static_cast<std::uint16_t>(entries.size()));
    append_u16(out, static_cast<std::uint16_t>(entries.size()));
    append_u32(out, directory_size);
    append_u32(out, directory_offset);
    append_u16(out, 0);
    return out;
}

/// Writes bytes to a uniquely named file in the test temporary directory and
/// removes it on destruction.
class TemporaryFile {
public:
    TemporaryFile(std::string file_name, const std::vector<std::uint8_t>& bytes)
        : path_(std::filesystem::path(::testing::TempDir()) / std::move(file_name)) {
        std::ofstream output(path_, std::ios::binary | std::ios::trunc);
        if (!bytes.empty()) {
            output.write(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<std::streamsize>(bytes.size()));
        }
    }

    ~TemporaryFile() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    TemporaryFile(const TemporaryFile&) = delete;
    TemporaryFile& operator=(const TemporaryFile&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const {
        return path_;
    }

private:
    std::filesystem::path path_;
};

} // namespace veldroid::test
