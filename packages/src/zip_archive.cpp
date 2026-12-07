#include "veldroid/packages/zip_archive.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <optional>
#include <utility>

namespace veldroid::packages {
namespace {

constexpr std::uint32_t kEndOfCentralDirectorySignature = 0x06054B50U;
constexpr std::uint32_t kCentralDirectorySignature = 0x02014B50U;
constexpr std::uint32_t kLocalHeaderSignature = 0x04034B50U;
constexpr std::size_t kEndOfCentralDirectorySize = 22;
constexpr std::size_t kCentralDirectoryHeaderSize = 46;
constexpr std::uint64_t kMaxCentralDirectoryBytes = 256ULL * 1024ULL * 1024ULL;
constexpr std::size_t kMaxNameLength = 4096;
constexpr std::uint16_t kZip64Marker16 = 0xFFFFU;
constexpr std::uint32_t kZip64Marker32 = 0xFFFFFFFFU;

std::uint16_t read_u16(const std::uint8_t* data) {
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[0]) |
                                      static_cast<std::uint16_t>(
                                          static_cast<std::uint16_t>(data[1]) << 8U));
}

std::uint32_t read_u32(const std::uint8_t* data) {
    const std::uint32_t b0 = data[0];
    const std::uint32_t b1 = static_cast<std::uint32_t>(data[1]) << 8U;
    const std::uint32_t b2 = static_cast<std::uint32_t>(data[2]) << 16U;
    const std::uint32_t b3 = static_cast<std::uint32_t>(data[3]) << 24U;
    return b0 | b1 | b2 | b3;
}

ZipDirectory fail(std::string message) {
    ZipDirectory directory;
    directory.ok = false;
    directory.error = std::move(message);
    return directory;
}

bool read_range(std::ifstream& input, std::uint64_t offset, std::uint8_t* data,
                std::size_t size) {
    input.clear();
    input.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!input) {
        return false;
    }
    if (size == 0) {
        return true;
    }
    input.read(reinterpret_cast<char*>(data), static_cast<std::streamsize>(size));
    return input.gcount() == static_cast<std::streamsize>(size);
}

} // namespace

ZipDirectory read_zip_directory(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return fail("Cannot open '" + path.string() + "'.");
    }

    input.seekg(0, std::ios::end);
    const std::streamoff end = input.tellg();
    if (end < 0) {
        return fail("Cannot determine the size of '" + path.string() + "'.");
    }
    const auto file_size = static_cast<std::uint64_t>(end);
    if (file_size < kEndOfCentralDirectorySize) {
        return fail("The file is too small to be a ZIP archive.");
    }

    const std::uint64_t tail_size =
        std::min<std::uint64_t>(file_size, kEndOfCentralDirectorySize + 65535ULL);
    std::vector<std::uint8_t> tail(static_cast<std::size_t>(tail_size));
    if (!read_range(input, file_size - tail_size, tail.data(), tail.size())) {
        return fail("Cannot read the end of the archive.");
    }

    std::optional<std::size_t> eocd;
    for (std::size_t offset = tail.size() - kEndOfCentralDirectorySize + 1; offset-- > 0;) {
        if (read_u32(&tail[offset]) != kEndOfCentralDirectorySignature) {
            continue;
        }
        const std::uint16_t comment_length = read_u16(&tail[offset + 20]);
        if (offset + kEndOfCentralDirectorySize + comment_length == tail.size()) {
            eocd = offset;
            break;
        }
    }
    if (!eocd.has_value()) {
        return fail("No ZIP end-of-central-directory record was found.");
    }

    const std::uint16_t entry_count = read_u16(&tail[*eocd + 10]);
    const std::uint32_t directory_size = read_u32(&tail[*eocd + 12]);
    const std::uint32_t directory_offset = read_u32(&tail[*eocd + 16]);

    if (entry_count == kZip64Marker16 || directory_size == kZip64Marker32 ||
        directory_offset == kZip64Marker32) {
        return fail("ZIP64 archives are not supported.");
    }
    if (static_cast<std::uint64_t>(directory_offset) + directory_size > file_size) {
        return fail("The central directory points outside the file.");
    }
    if (directory_size > kMaxCentralDirectoryBytes) {
        return fail("The central directory is larger than the supported limit.");
    }

    std::vector<std::uint8_t> directory(directory_size);
    if (!read_range(input, directory_offset, directory.data(), directory.size())) {
        return fail("Cannot read the central directory.");
    }

    ZipDirectory result;
    result.ok = true;
    result.entries.reserve(entry_count);

    std::size_t position = 0;
    for (std::uint16_t index = 0; index < entry_count; ++index) {
        if (position + kCentralDirectoryHeaderSize > directory.size()) {
            return fail("The central directory ended before every entry was read.");
        }
        if (read_u32(&directory[position]) != kCentralDirectorySignature) {
            return fail("A central directory entry has an invalid signature.");
        }

        const std::uint16_t method = read_u16(&directory[position + 10]);
        const std::uint32_t compressed_size = read_u32(&directory[position + 20]);
        const std::uint32_t uncompressed_size = read_u32(&directory[position + 24]);
        const std::uint16_t name_length = read_u16(&directory[position + 28]);
        const std::uint16_t extra_length = read_u16(&directory[position + 30]);
        const std::uint16_t comment_length = read_u16(&directory[position + 32]);
        const std::uint32_t local_offset = read_u32(&directory[position + 42]);

        if (name_length == 0 || name_length > kMaxNameLength) {
            return fail("A central directory entry has an invalid name length.");
        }
        const std::size_t record_size = kCentralDirectoryHeaderSize + name_length +
                                        extra_length + comment_length;
        if (record_size > directory.size() - position) {
            return fail("A central directory entry is truncated.");
        }

        std::string name(reinterpret_cast<const char*>(&directory[position + kCentralDirectoryHeaderSize]),
                         name_length);
        if (name.find('\0') != std::string::npos) {
            return fail("A central directory entry name contains a NUL byte.");
        }

        ZipEntry entry;
        entry.compression_method = method;
        entry.compressed_size = compressed_size;
        entry.uncompressed_size = uncompressed_size;
        entry.local_header_offset = local_offset;
        entry.is_directory = name.back() == '/';
        entry.name = std::move(name);
        result.entries.push_back(std::move(entry));

        position += record_size;
    }

    return result;
}

ZipEntryData read_zip_entry(const std::filesystem::path& path, std::string_view entry_name,
                            std::size_t max_bytes) {
    const auto entry_error = [](std::string message) {
        ZipEntryData data;
        data.ok = false;
        data.error = std::move(message);
        return data;
    };

    const ZipDirectory directory = read_zip_directory(path);
    if (!directory.ok) {
        return entry_error(directory.error);
    }

    const ZipEntry* selected = nullptr;
    for (const auto& entry : directory.entries) {
        if (!entry.is_directory && std::string_view(entry.name) == entry_name) {
            selected = &entry;
            break;
        }
    }
    if (selected == nullptr) {
        return entry_error("The archive does not contain '" + std::string(entry_name) + "'.");
    }
    if (selected->compression_method != 0 && selected->compression_method != 8) {
        return entry_error("The entry uses unsupported compression method " +
                           std::to_string(selected->compression_method) + ".");
    }
    if (selected->uncompressed_size > max_bytes) {
        return entry_error("The entry expands to more than the allowed size.");
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return entry_error("Cannot open '" + path.string() + "'.");
    }
    input.seekg(0, std::ios::end);
    const std::streamoff file_end = input.tellg();
    if (file_end < 0) {
        return entry_error("Cannot determine the size of '" + path.string() + "'.");
    }
    const auto file_size = static_cast<std::uint64_t>(file_end);

    if (selected->local_header_offset > file_size ||
        file_size - selected->local_header_offset < 30) {
        return entry_error("The entry's local header lies outside the file.");
    }

    std::array<std::uint8_t, 30> local{};
    if (!read_range(input, selected->local_header_offset, local.data(), local.size())) {
        return entry_error("Cannot read the entry's local header.");
    }
    if (read_u32(local.data()) != kLocalHeaderSignature) {
        return entry_error("The entry's local header signature is invalid.");
    }

    const std::uint16_t name_length = read_u16(&local[26]);
    const std::uint16_t extra_length = read_u16(&local[28]);
    const std::uint64_t data_offset = selected->local_header_offset + 30U + name_length +
                                      extra_length;
    if (data_offset > file_size || selected->compressed_size > file_size - data_offset) {
        return entry_error("The entry's data lies outside the file.");
    }

    const std::uint64_t compressed_limit =
        static_cast<std::uint64_t>(max_bytes) + 1024ULL * 1024ULL;
    if (selected->compressed_size > compressed_limit) {
        return entry_error("The compressed entry is larger than the allowed size.");
    }

    std::vector<std::uint8_t> compressed(static_cast<std::size_t>(selected->compressed_size));
    if (!compressed.empty() &&
        !read_range(input, data_offset, compressed.data(), compressed.size())) {
        return entry_error("Cannot read the entry's data.");
    }

    if (selected->compression_method == 0) {
        if (selected->compressed_size != selected->uncompressed_size) {
            return entry_error("The stored entry's sizes disagree.");
        }
        ZipEntryData data;
        data.ok = true;
        data.bytes = std::move(compressed);
        return data;
    }

    std::vector<std::uint8_t> output(static_cast<std::size_t>(selected->uncompressed_size));
    std::uint8_t overflow_byte = 0;

    z_stream stream{};
    stream.next_in = compressed.empty() ? nullptr : const_cast<Bytef*>(compressed.data());
    stream.avail_in = static_cast<uInt>(compressed.size());
    stream.next_out = output.empty() ? &overflow_byte : output.data();
    stream.avail_out = output.empty() ? 1U : static_cast<uInt>(output.size());

    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        return entry_error("Cannot initialize the decompressor.");
    }
    const int status = inflate(&stream, Z_FINISH);
    const std::uint64_t produced = stream.total_out;
    std::string detail =
        stream.msg == nullptr ? std::string{} : std::string(" (") + stream.msg + ")";
    inflateEnd(&stream);

    if (status != Z_STREAM_END) {
        return entry_error("The entry is not a complete deflate stream" + detail + ".");
    }
    if (produced != selected->uncompressed_size) {
        return entry_error("The decompressed size does not match the central directory.");
    }

    ZipEntryData data;
    data.ok = true;
    data.bytes = std::move(output);
    return data;
}

} // namespace veldroid::packages
