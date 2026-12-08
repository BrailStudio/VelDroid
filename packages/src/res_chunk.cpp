#include "res_chunk.hpp"

namespace veldroid::packages::res_detail {
namespace {

constexpr std::size_t kMaxStrings = 200000;

void append_utf8(std::string& out, std::uint32_t code_point) {
    if (code_point <= 0x7FU) {
        out.push_back(static_cast<char>(code_point));
    } else if (code_point <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (code_point >> 6U)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else if (code_point <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (code_point >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else if (code_point <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | (code_point >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    }
}

bool decode_utf8_string(std::span<const std::uint8_t> data, std::size_t& position,
                        std::size_t end, std::string& out, std::string& error) {
    const auto decode_length = [&](std::size_t& value) {
        if (position >= end) {
            return false;
        }
        const std::uint8_t first = data[position++];
        if ((first & 0x80U) != 0) {
            if (position >= end) {
                return false;
            }
            value = (static_cast<std::size_t>(first & 0x7FU) << 8U) | data[position++];
        } else {
            value = first;
        }
        return true;
    };

    std::size_t character_length = 0;
    std::size_t byte_length = 0;
    if (!decode_length(character_length) || !decode_length(byte_length)) {
        error = "A UTF-8 string length is truncated.";
        return false;
    }
    (void)character_length;

    if (byte_length > end - position) {
        error = "A UTF-8 string runs past the string pool.";
        return false;
    }
    if (byte_length == 0) {
        out.clear();
    } else {
        out.assign(reinterpret_cast<const char*>(&data[position]), byte_length);
    }
    position += byte_length;

    if (position >= end || data[position] != 0) {
        error = "A UTF-8 string is not NUL terminated.";
        return false;
    }
    ++position;
    return true;
}

bool decode_utf16_string(std::span<const std::uint8_t> data, std::size_t& position,
                         std::size_t end, std::string& out, std::string& error) {
    if (end - position < 2) {
        error = "A UTF-16 string length is truncated.";
        return false;
    }

    const std::uint16_t first = read_u16(&data[position]);
    position += 2;
    std::size_t length = first;
    if ((first & 0x8000U) != 0) {
        if (end - position < 2) {
            error = "A long UTF-16 string length is truncated.";
            return false;
        }
        const std::uint16_t second = read_u16(&data[position]);
        position += 2;
        length = (static_cast<std::size_t>(first & 0x7FFFU) << 16U) | second;
    }

    if (length > (end - position) / 2) {
        error = "A UTF-16 string runs past the string pool.";
        return false;
    }

    out.clear();
    for (std::size_t index = 0; index < length; ++index) {
        const std::uint16_t unit = read_u16(&data[position]);
        position += 2;

        std::uint32_t code_point = unit;
        if (unit >= 0xD800U && unit <= 0xDBFFU) {
            if (index + 1 >= length || end - position < 2) {
                error = "A UTF-16 string ends with an unpaired surrogate.";
                return false;
            }
            const std::uint16_t low = read_u16(&data[position]);
            position += 2;
            if (low < 0xDC00U || low > 0xDFFFU) {
                error = "A UTF-16 string has an invalid surrogate pair.";
                return false;
            }
            code_point = 0x10000U + ((static_cast<std::uint32_t>(unit) - 0xD800U) << 10U) +
                         (static_cast<std::uint32_t>(low) - 0xDC00U);
            ++index;
        } else if (unit >= 0xDC00U && unit <= 0xDFFFU) {
            error = "A UTF-16 string starts with a low surrogate.";
            return false;
        }

        append_utf8(out, code_point);
    }

    if (end - position < 2 || read_u16(&data[position]) != 0) {
        error = "A UTF-16 string is not NUL terminated.";
        return false;
    }
    position += 2;
    return true;
}

} // namespace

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

bool read_chunk(std::span<const std::uint8_t> data, std::size_t offset, std::size_t limit,
                Chunk& chunk, std::string& error) {
    if (limit > data.size()) {
        limit = data.size();
    }
    if (offset > limit || limit - offset < 8) {
        error = "The document ended before a chunk header.";
        return false;
    }

    chunk.type = read_u16(&data[offset]);
    chunk.header_size = read_u16(&data[offset + 2]);
    chunk.size = read_u32(&data[offset + 4]);
    chunk.offset = offset;

    if (chunk.header_size < 8) {
        error = "A chunk has an invalid header size.";
        return false;
    }
    if (chunk.size < chunk.header_size || chunk.size > limit - offset) {
        error = "A chunk has an invalid size.";
        return false;
    }
    return true;
}

bool parse_string_pool(std::span<const std::uint8_t> data, const Chunk& chunk,
                       std::vector<std::string>& strings, std::string& error) {
    if (chunk.header_size < 28) {
        error = "The string pool header is too small.";
        return false;
    }

    const std::uint32_t count = read_u32(&data[chunk.offset + 8]);
    const std::uint32_t style_count = read_u32(&data[chunk.offset + 12]);
    const std::uint32_t flags = read_u32(&data[chunk.offset + 16]);
    const std::uint32_t strings_start = read_u32(&data[chunk.offset + 20]);

    if (count > kMaxStrings || style_count > kMaxStrings) {
        error = "The string pool declares too many strings.";
        return false;
    }
    if (strings_start > chunk.size || strings_start < chunk.header_size) {
        error = "The string pool data offset is invalid.";
        return false;
    }

    const std::size_t offsets_begin = chunk.offset + chunk.header_size;
    const std::size_t offsets_bytes = static_cast<std::size_t>(count) * 4U;
    if (offsets_bytes > chunk.size - chunk.header_size) {
        error = "The string pool offset table is truncated.";
        return false;
    }
    if (static_cast<std::size_t>(strings_start) <
        static_cast<std::size_t>(chunk.header_size) + offsets_bytes) {
        error = "The string pool data overlaps its offset table.";
        return false;
    }

    const bool utf8 = (flags & 0x100U) != 0;
    const std::size_t data_begin = chunk.offset + strings_start;
    const std::size_t end = chunk.offset + chunk.size;

    strings.clear();
    strings.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const std::uint32_t relative = read_u32(&data[offsets_begin + index * 4U]);
        if (relative > chunk.size - strings_start) {
            error = "A string pool entry points outside the pool.";
            return false;
        }

        std::size_t position = data_begin + relative;
        std::string value;
        const bool decoded = utf8 ? decode_utf8_string(data, position, end, value, error)
                                  : decode_utf16_string(data, position, end, value, error);
        if (!decoded) {
            return false;
        }
        strings.push_back(std::move(value));
    }
    return true;
}

std::optional<std::string> resolve_string_index(std::uint32_t index,
                                                const std::vector<std::string>& strings,
                                                std::string& error) {
    if (index == kNoIndex) {
        return std::nullopt;
    }
    if (index >= strings.size()) {
        error = "A string index is out of range.";
        return std::nullopt;
    }
    return strings[index];
}

} // namespace veldroid::packages::res_detail
