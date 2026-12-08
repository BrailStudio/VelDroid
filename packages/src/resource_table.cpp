#include "veldroid/packages/resource_table.hpp"

#include "res_chunk.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace veldroid::packages {
namespace {

using res_detail::Chunk;
using res_detail::read_u16;
using res_detail::read_u32;

constexpr std::uint16_t kTableChunkType = 0x0002U;
constexpr std::uint16_t kStringPoolChunkType = 0x0001U;
constexpr std::uint16_t kPackageChunkType = 0x0200U;
constexpr std::uint16_t kTypeChunkType = 0x0201U;

constexpr std::uint8_t kTypeFlagSparse = 0x01U;
constexpr std::uint8_t kTypeFlagOffset16 = 0x02U;
constexpr std::uint16_t kEntryFlagComplex = 0x0001U;
constexpr std::uint8_t kValueTypeString = 0x03U;
constexpr std::uint16_t kNoEntry16 = 0xFFFFU;

/// A hostile table cannot make the parser run forever, even with valid sizes.
constexpr std::size_t kMaxChunks = 20000;

/// Reads the configuration that follows a `ResTable_type` header. Only the
/// default configuration (all fields zero) is preferred; any other config is
/// used as a fallback so a locale-specific table still yields a value.
bool read_default_config(std::span<const std::uint8_t> data, const Chunk& chunk,
                         bool& is_default, std::string& error) {
    if (chunk.header_size < 24) {
        error = "A resource type header is too small.";
        return false;
    }

    const std::size_t config_offset = chunk.offset + 20;
    const std::uint32_t config_size = read_u32(&data[config_offset]);
    if (config_size < 4 || config_size > static_cast<std::uint32_t>(chunk.header_size - 20)) {
        error = "A resource type configuration size is invalid.";
        return false;
    }

    is_default = true;
    for (std::size_t index = 24; index < 20U + config_size; ++index) {
        if (data[chunk.offset + index] != 0) {
            is_default = false;
            break;
        }
    }
    return true;
}

struct TypeEntry {
    bool found = false;
    bool is_string = false;
    std::uint32_t string_index = 0;
};

/// Finds the entry offset for one index, honouring the sparse and 16-bit offset
/// encodings that modern AAPT2 tables use.
bool entry_offset(std::span<const std::uint8_t> data, const Chunk& chunk,
                  std::uint32_t entry_index, bool& present, std::uint32_t& relative,
                  std::string& error) {
    present = false;
    relative = 0;

    if (chunk.header_size < 20) {
        error = "A resource type header is too small.";
        return false;
    }

    const std::uint32_t count = read_u32(&data[chunk.offset + 12]);
    const std::uint32_t entries_start = read_u32(&data[chunk.offset + 16]);
    if (entries_start < chunk.header_size || entries_start > chunk.size) {
        error = "A resource type entry data offset is invalid.";
        return false;
    }

    const std::uint8_t flags = data[chunk.offset + 9];
    const std::size_t offsets_begin = chunk.offset + chunk.header_size;
    const std::size_t available = chunk.size - chunk.header_size;

    if ((flags & kTypeFlagSparse) != 0) {
        if (static_cast<std::uint64_t>(count) * 4U > available) {
            error = "A sparse resource offset table is truncated.";
            return false;
        }
        for (std::uint32_t index = 0; index < count; ++index) {
            const std::size_t base = offsets_begin + static_cast<std::size_t>(index) * 4U;
            const std::uint16_t sparse_index = read_u16(&data[base]);
            if (sparse_index != entry_index) {
                continue;
            }
            const std::uint16_t value = read_u16(&data[base + 2]);
            present = true;
            relative = static_cast<std::uint32_t>(value) * 4U;
            return true;
        }
        return true;
    }

    if ((flags & kTypeFlagOffset16) != 0) {
        if (static_cast<std::uint64_t>(count) * 2U > available) {
            error = "A 16-bit resource offset table is truncated.";
            return false;
        }
        if (entry_index >= count) {
            return true;
        }
        const std::uint16_t value = read_u16(&data[offsets_begin +
                                                 static_cast<std::size_t>(entry_index) * 2U]);
        if (value == kNoEntry16) {
            return true;
        }
        present = true;
        relative = static_cast<std::uint32_t>(value) * 4U;
        return true;
    }

    if (static_cast<std::uint64_t>(count) * 4U > available) {
        error = "A resource offset table is truncated.";
        return false;
    }
    if (entry_index >= count) {
        return true;
    }

    const std::uint32_t value =
        read_u32(&data[offsets_begin + static_cast<std::size_t>(entry_index) * 4U]);
    if (value == res_detail::kNoIndex) {
        return true;
    }
    present = true;
    relative = value;
    return true;
}

bool read_type_entry(std::span<const std::uint8_t> data, const Chunk& chunk,
                     std::uint32_t entry_index, TypeEntry& entry, std::string& error) {
    entry = TypeEntry{};

    bool present = false;
    std::uint32_t relative = 0;
    if (!entry_offset(data, chunk, entry_index, present, relative, error)) {
        return false;
    }
    if (!present) {
        return true;
    }

    const std::uint32_t entries_start = read_u32(&data[chunk.offset + 16]);
    const std::size_t chunk_end = chunk.offset + chunk.size;
    const std::size_t entries_begin = chunk.offset + entries_start;
    if (entries_begin > chunk_end || relative > chunk_end - entries_begin) {
        error = "A resource entry points outside its type chunk.";
        return false;
    }
    const std::size_t entry_offset_absolute = entries_begin + relative;
    if (chunk_end - entry_offset_absolute < 8) {
        error = "A resource entry points outside its type chunk.";
        return false;
    }

    const std::size_t entry_size = read_u16(&data[entry_offset_absolute]);
    const std::uint16_t entry_flags = read_u16(&data[entry_offset_absolute + 2]);
    if (entry_size < 8 || entry_size > chunk_end - entry_offset_absolute) {
        error = "A resource entry has an invalid size.";
        return false;
    }

    entry.found = true;
    if ((entry_flags & kEntryFlagComplex) != 0) {
        // Map/array entry: not a string value.
        return true;
    }

    if (chunk_end - entry_offset_absolute - entry_size < 8) {
        error = "A resource entry has an invalid size.";
        return false;
    }

    const std::size_t value_offset = entry_offset_absolute + entry_size;
    const std::uint8_t value_type = data[value_offset + 3];
    if (value_type != kValueTypeString) {
        return true;
    }

    entry.is_string = true;
    entry.string_index = read_u32(&data[value_offset + 4]);
    return true;
}

struct PackageLookup {
    bool package_found = false;
    bool default_found = false;
    std::string default_value;
    std::optional<std::string> fallback;
};

bool lookup_package(std::span<const std::uint8_t> data, const Chunk& package,
                    std::uint32_t wanted_package, std::uint32_t wanted_type,
                    std::uint32_t wanted_entry, const std::vector<std::string>& globals,
                    PackageLookup& out, std::string& error) {
    if (package.header_size < 284) {
        error = "A resource package header is too small.";
        return false;
    }
    if ((read_u32(&data[package.offset + 8]) & 0xFFU) != wanted_package) {
        return true;
    }
    out.package_found = true;

    const std::size_t end = package.offset + package.size;
    std::size_t position = package.offset + package.header_size;
    std::size_t chunks = 0;

    while (position < end) {
        if (++chunks > kMaxChunks) {
            error = "A resource package has too many chunks.";
            return false;
        }

        Chunk chunk;
        if (!res_detail::read_chunk(data, position, end, chunk, error)) {
            return false;
        }

        if (chunk.type == kTypeChunkType) {
            if (chunk.header_size < 24) {
                error = "A resource type header is too small.";
                return false;
            }
            if (static_cast<std::uint32_t>(data[chunk.offset + 8]) == wanted_type) {
                bool is_default = false;
                if (!read_default_config(data, chunk, is_default, error)) {
                    return false;
                }

                TypeEntry entry;
                if (!read_type_entry(data, chunk, wanted_entry, entry, error)) {
                    return false;
                }
                if (entry.found && entry.is_string) {
                    if (entry.string_index >= globals.size()) {
                        error = "A string resource index is out of range.";
                        return false;
                    }
                    if (is_default) {
                        out.default_found = true;
                        out.default_value = globals[entry.string_index];
                        return true;
                    }
                    if (!out.fallback.has_value()) {
                        out.fallback = globals[entry.string_index];
                    }
                }
            }
        }

        position += chunk.size;
    }
    return true;
}

} // namespace

ResourceStringLookup resolve_string_resource(std::span<const std::uint8_t> table,
                                             std::uint32_t resource_id) {
    ResourceStringLookup result;

    if (table.size() < 12) {
        result.error = "The resource table is too small.";
        return result;
    }

    res_detail::Chunk header;
    if (!res_detail::read_chunk(table, 0, table.size(), header, result.error)) {
        return result;
    }
    if (header.type != kTableChunkType) {
        result.error = "The document is not an Android resource table.";
        return result;
    }

    const std::uint32_t wanted_package = (resource_id >> 24U) & 0xFFU;
    const std::uint32_t wanted_type = (resource_id >> 16U) & 0xFFU;
    const std::uint32_t wanted_entry = resource_id & 0xFFFFU;

    const std::size_t table_end = header.offset + header.size;
    std::vector<std::string> globals;
    bool have_globals = false;
    PackageLookup lookup;

    std::size_t position = header.header_size;
    std::size_t chunks = 0;
    while (position < table_end) {
        if (++chunks > kMaxChunks) {
            result.error = "The resource table has too many chunks.";
            return result;
        }

        Chunk chunk;
        if (!res_detail::read_chunk(table, position, table_end, chunk, result.error)) {
            return result;
        }

        if (chunk.type == kStringPoolChunkType) {
            if (have_globals) {
                result.error = "The resource table contains more than one global string pool.";
                return result;
            }
            if (!res_detail::parse_string_pool(table, chunk, globals, result.error)) {
                return result;
            }
            have_globals = true;
        } else if (chunk.type == kPackageChunkType) {
            if (!lookup_package(table, chunk, wanted_package, wanted_type, wanted_entry, globals,
                                lookup, result.error)) {
                return result;
            }
        }

        position += chunk.size;
    }

    if (!lookup.package_found) {
        result.error = "The resource table has no package for that reference.";
        return result;
    }
    if (lookup.default_found) {
        result.resolved = true;
        result.value = std::move(lookup.default_value);
        return result;
    }
    if (lookup.fallback.has_value()) {
        result.resolved = true;
        result.value = std::move(*lookup.fallback);
    }
    return result;
}

} // namespace veldroid::packages
