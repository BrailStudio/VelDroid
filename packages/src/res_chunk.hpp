#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace veldroid::packages::res_detail {

/// Absent string, offset or entry index in the binary resource formats.
inline constexpr std::uint32_t kNoIndex = 0xFFFFFFFFU;

struct Chunk {
    std::uint16_t type = 0;
    std::uint16_t header_size = 0;
    std::uint32_t size = 0;
    std::size_t offset = 0;
};

std::uint16_t read_u16(const std::uint8_t* data);
std::uint32_t read_u32(const std::uint8_t* data);

/// Reads a chunk header at `offset` and verifies that the chunk fits inside
/// `limit` (which is clamped to the buffer size). Shared by the binary XML and
/// resource-table readers.
bool read_chunk(std::span<const std::uint8_t> data, std::size_t offset, std::size_t limit,
                Chunk& chunk, std::string& error);

/// Decodes a `ResStringPool` chunk (UTF-8 or UTF-16) into UTF-8 strings.
bool parse_string_pool(std::span<const std::uint8_t> data, const Chunk& chunk,
                       std::vector<std::string>& strings, std::string& error);

/// Resolves a pool index, treating `kNoIndex` as absent.
std::optional<std::string> resolve_string_index(std::uint32_t index,
                                                const std::vector<std::string>& strings,
                                                std::string& error);

} // namespace veldroid::packages::res_detail
