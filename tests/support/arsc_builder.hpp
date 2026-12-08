#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace veldroid::test {

/// How a type chunk stores its entry offsets.
enum class ArscEncoding {
    Normal,
    Offset16,
    Sparse,
};

struct ArscEntry {
    std::string value;
    /// A map/array entry stores no string value. The builder still emits the
    /// minimum map bytes so the chunk layout stays realistic.
    bool complex = false;
    /// `Res_value::dataType`; 0x03 is `TYPE_STRING`, 0x01 `TYPE_REFERENCE`.
    std::uint8_t data_type = 0x03U;
};

struct ArscTypeChunk {
    bool default_config = true;
    std::vector<ArscEntry> entries;
};

inline void arsc_put_u16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
}

inline void arsc_put_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
}

inline void arsc_append_chunk(std::vector<std::uint8_t>& out, std::uint16_t type,
                              std::uint16_t header_size,
                              const std::vector<std::uint8_t>& payload) {
    arsc_put_u16(out, type);
    arsc_put_u16(out, header_size);
    arsc_put_u32(out, static_cast<std::uint32_t>(8U + payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
}

/// UTF-8 `ResStringPool` chunk. All test strings are short enough for the
/// one-byte length form; the pool reader ignores the character count anyway.
inline std::vector<std::uint8_t> arsc_string_pool(
    const std::vector<std::string>& values) {
    std::vector<std::uint8_t> offsets;
    std::vector<std::uint8_t> data;
    for (const auto& value : values) {
        arsc_put_u32(offsets, static_cast<std::uint32_t>(data.size()));
        data.push_back(static_cast<std::uint8_t>(value.size() & 0xFFU));
        data.push_back(static_cast<std::uint8_t>(value.size() & 0xFFU));
        data.insert(data.end(), value.begin(), value.end());
        data.push_back(0);
    }

    std::vector<std::uint8_t> payload;
    arsc_put_u32(payload, static_cast<std::uint32_t>(values.size()));
    arsc_put_u32(payload, 0);                                                  // styles
    arsc_put_u32(payload, 0x100U);                                             // UTF-8
    arsc_put_u32(payload, static_cast<std::uint32_t>(28U + offsets.size()));   // strings start
    arsc_put_u32(payload, 0);                                                  // styles start
    payload.insert(payload.end(), offsets.begin(), offsets.end());
    payload.insert(payload.end(), data.begin(), data.end());

    std::vector<std::uint8_t> out;
    arsc_append_chunk(out, 0x0001U, 28U, payload);
    return out;
}

inline std::vector<std::uint8_t> arsc_type_chunk(std::uint8_t type_id, bool default_config,
                                                 ArscEncoding encoding,
                                                 const std::vector<std::uint32_t>& string_indices,
                                                 const std::vector<bool>& complex,
                                                 const std::vector<std::uint8_t>& data_types) {
    std::vector<std::vector<std::uint8_t>> entry_data;
    std::vector<std::uint32_t> entry_offsets;
    std::uint32_t cursor = 0;

    for (std::size_t index = 0; index < string_indices.size(); ++index) {
        entry_offsets.push_back(cursor);

        std::vector<std::uint8_t> entry;
        arsc_put_u16(entry, complex[index] ? 16U : 8U); // ResTable_entry size
        arsc_put_u16(entry, complex[index] ? 1U : 0U);
        arsc_put_u32(entry, 0U); // key index
        if (complex[index]) {
            arsc_put_u32(entry, 0U);
            arsc_put_u32(entry, 0U);
        } else {
            arsc_put_u16(entry, 8U);
            entry.push_back(0);
            entry.push_back(data_types[index]);
            arsc_put_u32(entry, string_indices[index]);
        }
        cursor += static_cast<std::uint32_t>(entry.size());
        entry_data.push_back(std::move(entry));
    }

    std::vector<std::uint8_t> offsets;
    for (std::size_t index = 0; index < entry_offsets.size(); ++index) {
        if (encoding == ArscEncoding::Normal) {
            arsc_put_u32(offsets, entry_offsets[index]);
        } else if (encoding == ArscEncoding::Offset16) {
            arsc_put_u16(offsets, static_cast<std::uint16_t>(entry_offsets[index] / 4U));
        } else {
            arsc_put_u16(offsets, static_cast<std::uint16_t>(index));
            arsc_put_u16(offsets, static_cast<std::uint16_t>(entry_offsets[index] / 4U));
        }
    }

    constexpr std::uint32_t kConfigSize = 28U;
    constexpr std::uint32_t kHeaderSize = 20U + kConfigSize;

    std::vector<std::uint8_t> payload;
    payload.push_back(type_id);
    payload.push_back(encoding == ArscEncoding::Offset16
                          ? 0x02U
                          : (encoding == ArscEncoding::Sparse ? 0x01U : 0x00U));
    arsc_put_u16(payload, 0U); // reserved
    arsc_put_u32(payload, static_cast<std::uint32_t>(entry_offsets.size()));
    arsc_put_u32(payload, kHeaderSize + static_cast<std::uint32_t>(offsets.size()));
    arsc_put_u32(payload, kConfigSize);
    payload.resize(payload.size() + kConfigSize - 4U, 0);
    if (!default_config) {
        // A non-zero locale byte is enough to make this a non-default config.
        payload[20] = 0x01U;
    }
    payload.insert(payload.end(), offsets.begin(), offsets.end());
    for (const auto& entry : entry_data) {
        payload.insert(payload.end(), entry.begin(), entry.end());
    }

    std::vector<std::uint8_t> out;
    arsc_append_chunk(out, 0x0201U, static_cast<std::uint16_t>(kHeaderSize), payload);
    return out;
}

inline std::vector<std::uint8_t> arsc_package(std::uint8_t package_id,
                                              const std::vector<std::uint8_t>& inner) {
    std::vector<std::uint8_t> body;
    arsc_put_u32(body, package_id);
    body.resize(body.size() + 256U, 0); // name[128], unused by the reader
    arsc_put_u32(body, 0U); // typeStrings
    arsc_put_u32(body, 0U); // lastPublicType
    arsc_put_u32(body, 0U); // keyStrings
    arsc_put_u32(body, 0U); // lastPublicKey
    arsc_put_u32(body, 0U); // reserved to reach the 288-byte header
    body.insert(body.end(), inner.begin(), inner.end());

    std::vector<std::uint8_t> out;
    arsc_append_chunk(out, 0x0200U, 288U, body);
    return out;
}

/// Builds a minimal resources.arsc with one package, one type and one or more
/// type chunks (one per configuration). Resource ids are
/// `(package_id << 24) | (type_id << 16) | entry_index`.
inline std::vector<std::uint8_t> build_arsc(const std::vector<ArscTypeChunk>& chunks,
                                            std::uint8_t package_id = 0x7FU,
                                            std::uint8_t type_id = 1U,
                                            ArscEncoding encoding = ArscEncoding::Normal) {
    std::vector<std::string> globals;
    std::vector<std::vector<std::uint32_t>> indices;
    std::vector<std::vector<bool>> complex_flags;
    std::vector<std::vector<std::uint8_t>> data_types;

    for (const auto& chunk : chunks) {
        std::vector<std::uint32_t> chunk_indices;
        std::vector<bool> flags;
        std::vector<std::uint8_t> types;
        for (const auto& entry : chunk.entries) {
            chunk_indices.push_back(static_cast<std::uint32_t>(globals.size()));
            globals.push_back(entry.value);
            flags.push_back(entry.complex);
            types.push_back(entry.data_type);
        }
        indices.push_back(std::move(chunk_indices));
        complex_flags.push_back(std::move(flags));
        data_types.push_back(std::move(types));
    }

    std::vector<std::uint8_t> package_inner;
    for (std::size_t index = 0; index < chunks.size(); ++index) {
        const auto chunk = arsc_type_chunk(type_id, chunks[index].default_config, encoding,
                                           indices[index], complex_flags[index],
                                           data_types[index]);
        package_inner.insert(package_inner.end(), chunk.begin(), chunk.end());
    }

    const auto strings = arsc_string_pool(globals);
    const auto package = arsc_package(package_id, package_inner);

    std::vector<std::uint8_t> out;
    arsc_put_u16(out, 0x0002U); // RES_TABLE_TYPE
    arsc_put_u16(out, 12U);
    arsc_put_u32(out, static_cast<std::uint32_t>(12U + strings.size() + package.size()));
    arsc_put_u32(out, 1U); // package count
    out.insert(out.end(), strings.begin(), strings.end());
    out.insert(out.end(), package.begin(), package.end());
    return out;
}

} // namespace veldroid::test
