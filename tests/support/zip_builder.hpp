#pragma once

#include <gtest/gtest.h>
#include <zlib.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace veldroid::test {

struct ZipFixtureEntry {
    std::string name;
    std::uint32_t uncompressed_size = 0;
    std::vector<std::uint8_t> data;
    bool deflate = false;
    /// Written as-is when non-zero. Used to plant unsupported methods.
    std::uint16_t method = 0;

    ZipFixtureEntry() = default;

    ZipFixtureEntry(std::string entry_name, std::uint32_t size)
        : name(std::move(entry_name)), uncompressed_size(size) {}

    ZipFixtureEntry(std::string entry_name, std::uint32_t size,
                    std::vector<std::uint8_t> payload, bool is_deflated = false,
                    std::uint16_t compression_method = 0)
        : name(std::move(entry_name)),
          uncompressed_size(size),
          data(std::move(payload)),
          deflate(is_deflated),
          method(compression_method) {}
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

inline std::vector<std::uint8_t> deflate_raw(const std::vector<std::uint8_t>& input) {
    z_stream stream{};
    if (deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK) {
        throw std::runtime_error("zlib deflate initialization failed");
    }

    std::vector<std::uint8_t> output(
        static_cast<std::size_t>(compressBound(static_cast<uLong>(input.size()))));
    stream.next_in = input.empty() ? nullptr : const_cast<Bytef*>(input.data());
    stream.avail_in = static_cast<uInt>(input.size());
    stream.next_out = output.data();
    stream.avail_out = static_cast<uInt>(output.size());

    const int status = deflate(&stream, Z_FINISH);
    if (status != Z_STREAM_END) {
        deflateEnd(&stream);
        throw std::runtime_error("zlib deflate failed");
    }
    output.resize(static_cast<std::size_t>(stream.total_out));
    deflateEnd(&stream);
    return output;
}

/// Builds a minimal ZIP archive. Entries without payload bytes keep the declared
/// size but write no data, which is enough for central-directory tests.
inline std::vector<std::uint8_t> build_zip(const std::vector<ZipFixtureEntry>& entries) {
    std::vector<std::uint8_t> out;
    std::vector<std::uint32_t> local_offsets;
    std::vector<std::uint32_t> compressed_sizes;
    std::vector<std::uint32_t> uncompressed_sizes;
    std::vector<std::uint16_t> methods;
    std::vector<std::vector<std::uint8_t>> payloads;
    local_offsets.reserve(entries.size());
    compressed_sizes.reserve(entries.size());
    uncompressed_sizes.reserve(entries.size());
    methods.reserve(entries.size());
    payloads.reserve(entries.size());

    for (const auto& entry : entries) {
        std::vector<std::uint8_t> payload;
        std::uint32_t uncompressed = entry.uncompressed_size;
        std::uint16_t method = entry.method;
        if (!entry.data.empty()) {
            uncompressed = static_cast<std::uint32_t>(entry.data.size());
            if (entry.deflate) {
                payload = deflate_raw(entry.data);
                if (method == 0) {
                    method = 8;
                }
            } else {
                payload = entry.data;
            }
        }
        compressed_sizes.push_back(static_cast<std::uint32_t>(payload.size()));
        uncompressed_sizes.push_back(uncompressed);
        methods.push_back(method);
        payloads.push_back(std::move(payload));
    }

    for (std::size_t index = 0; index < entries.size(); ++index) {
        const auto& entry = entries[index];
        local_offsets.push_back(static_cast<std::uint32_t>(out.size()));
        append_u32(out, 0x04034B50U);
        append_u16(out, 20);
        append_u16(out, 0);
        append_u16(out, methods[index]);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u32(out, 0);
        append_u32(out, compressed_sizes[index]);
        append_u32(out, uncompressed_sizes[index]);
        append_u16(out, static_cast<std::uint16_t>(entry.name.size()));
        append_u16(out, 0);
        out.insert(out.end(), entry.name.begin(), entry.name.end());
        out.insert(out.end(), payloads[index].begin(), payloads[index].end());
    }

    const auto directory_offset = static_cast<std::uint32_t>(out.size());
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const auto& entry = entries[index];
        append_u32(out, 0x02014B50U);
        append_u16(out, 20);
        append_u16(out, 20);
        append_u16(out, 0);
        append_u16(out, methods[index]);
        append_u16(out, 0);
        append_u16(out, 0);
        append_u32(out, 0);
        append_u32(out, compressed_sizes[index]);
        append_u32(out, uncompressed_sizes[index]);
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
