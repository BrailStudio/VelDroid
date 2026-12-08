#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace veldroid::test {

enum class AxmlValueKind {
    String,
    Int,
    Reference,
};

struct AxmlAttribute {
    std::string ns;
    std::string name;
    std::uint32_t resource_id = 0;
    AxmlValueKind kind = AxmlValueKind::String;
    std::string string_value;
    std::int32_t int_value = 0;
    bool explicit_string_index = false;
    std::uint32_t string_index = 0;
};

struct AxmlElement {
    std::string name;
    std::vector<AxmlAttribute> attributes;
    std::vector<AxmlElement> children;
};

struct AxmlOptions {
    bool utf8_pool = true;
    bool include_resource_map = true;
    bool include_namespace_chunks = true;
};

namespace axml_detail {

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

inline void append_bytes(std::vector<std::uint8_t>& out, const std::string& value) {
    out.insert(out.end(), value.begin(), value.end());
}

inline std::vector<std::uint16_t> utf8_to_utf16(const std::string& text) {
    std::vector<std::uint16_t> units;
    std::size_t index = 0;
    while (index < text.size()) {
        const auto first = static_cast<unsigned char>(text[index]);
        std::uint32_t code_point = 0;
        std::size_t length = 1;
        if (first < 0x80) {
            code_point = first;
        } else if ((first & 0xE0U) == 0xC0U && index + 1 < text.size()) {
            code_point = (static_cast<std::uint32_t>(first & 0x1FU) << 6U) |
                         (static_cast<std::uint32_t>(
                              static_cast<unsigned char>(text[index + 1])) &
                          0x3FU);
            length = 2;
        } else if ((first & 0xF0U) == 0xE0U && index + 2 < text.size()) {
            code_point =
                (static_cast<std::uint32_t>(first & 0x0FU) << 12U) |
                ((static_cast<std::uint32_t>(
                      static_cast<unsigned char>(text[index + 1])) &
                  0x3FU)
                 << 6U) |
                (static_cast<std::uint32_t>(
                     static_cast<unsigned char>(text[index + 2])) &
                 0x3FU);
            length = 3;
        } else if ((first & 0xF8U) == 0xF0U && index + 3 < text.size()) {
            code_point =
                (static_cast<std::uint32_t>(first & 0x07U) << 18U) |
                ((static_cast<std::uint32_t>(
                      static_cast<unsigned char>(text[index + 1])) &
                  0x3FU)
                 << 12U) |
                ((static_cast<std::uint32_t>(
                      static_cast<unsigned char>(text[index + 2])) &
                  0x3FU)
                 << 6U) |
                (static_cast<std::uint32_t>(
                     static_cast<unsigned char>(text[index + 3])) &
                 0x3FU);
            length = 4;
        } else {
            code_point = 0xFFFDU;
        }

        if (code_point <= 0xFFFFU) {
            units.push_back(static_cast<std::uint16_t>(code_point));
        } else {
            const std::uint32_t adjusted = code_point - 0x10000U;
            units.push_back(static_cast<std::uint16_t>(0xD800U + (adjusted >> 10U)));
            units.push_back(static_cast<std::uint16_t>(0xDC00U + (adjusted & 0x3FFU)));
        }
        index += length;
    }
    return units;
}

inline void append_pool_length(std::vector<std::uint8_t>& out, std::size_t value) {
    if (value < 0x80U) {
        out.push_back(static_cast<std::uint8_t>(value));
    } else {
        out.push_back(static_cast<std::uint8_t>(0x80U | ((value >> 8U) & 0x7FU)));
        out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    }
}

class StringTable {
public:
    std::uint32_t intern(const std::string& value) {
        const auto found = index_.find(value);
        if (found != index_.end()) {
            return found->second;
        }
        const auto index = static_cast<std::uint32_t>(values_.size());
        values_.push_back(value);
        index_.emplace(value, index);
        return index;
    }

    [[nodiscard]] const std::vector<std::string>& values() const {
        return values_;
    }

private:
    std::vector<std::string> values_;
    std::map<std::string, std::uint32_t> index_;
};

inline void collect(const AxmlElement& element, StringTable& table,
                    std::map<std::uint32_t, std::uint32_t>& resources) {
    table.intern(element.name);
    for (const auto& attribute : element.attributes) {
        if (!attribute.ns.empty()) {
            table.intern(attribute.ns);
        }
        const std::uint32_t name_index = table.intern(attribute.name);
        if (attribute.kind == AxmlValueKind::String) {
            table.intern(attribute.string_value);
        }
        if (attribute.resource_id != 0) {
            resources[name_index] = attribute.resource_id;
        }
    }
    for (const auto& child : element.children) {
        collect(child, table, resources);
    }
}

inline std::vector<std::uint8_t> make_chunk(std::uint16_t type, std::uint16_t header_size,
                                            const std::vector<std::uint8_t>& payload) {
    std::vector<std::uint8_t> out;
    append_u16(out, type);
    append_u16(out, header_size);
    append_u32(out, static_cast<std::uint32_t>(8U + payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

inline std::vector<std::uint8_t> build_string_pool(const std::vector<std::string>& values,
                                                   bool utf8) {
    std::vector<std::uint8_t> offsets;
    std::vector<std::uint8_t> data;

    for (const auto& value : values) {
        append_u32(offsets, static_cast<std::uint32_t>(data.size()));
        const auto units = utf8_to_utf16(value);
        if (utf8) {
            append_pool_length(data, units.size());
            append_pool_length(data, value.size());
            append_bytes(data, value);
            data.push_back(0);
        } else {
            if (units.size() < 0x8000U) {
                append_u16(data, static_cast<std::uint16_t>(units.size()));
            } else {
                append_u16(data, static_cast<std::uint16_t>(0x8000U |
                                                            ((units.size() >> 16U) & 0x7FFFU)));
                append_u16(data, static_cast<std::uint16_t>(units.size() & 0xFFFFU));
            }
            for (const auto unit : units) {
                append_u16(data, unit);
            }
            append_u16(data, 0);
        }
    }
    while ((data.size() % 4U) != 0) {
        data.push_back(0);
    }

    const std::uint32_t strings_start =
        static_cast<std::uint32_t>(28U + offsets.size());
    std::vector<std::uint8_t> payload;
    append_u32(payload, static_cast<std::uint32_t>(values.size()));
    append_u32(payload, 0);
    append_u32(payload, utf8 ? 0x100U : 0U);
    append_u32(payload, strings_start);
    append_u32(payload, 0);
    payload.insert(payload.end(), offsets.begin(), offsets.end());
    payload.insert(payload.end(), data.begin(), data.end());
    return make_chunk(0x0001U, 28U, payload);
}

inline std::vector<std::uint8_t> build_resource_map(
    std::size_t count, const std::map<std::uint32_t, std::uint32_t>& resources) {
    std::vector<std::uint8_t> payload;
    for (std::size_t index = 0; index < count; ++index) {
        const auto found = resources.find(static_cast<std::uint32_t>(index));
        append_u32(payload, found == resources.end() ? 0U : found->second);
    }
    return make_chunk(0x0180U, 8U, payload);
}

inline std::vector<std::uint8_t> build_attribute(const AxmlAttribute& attribute,
                                                 StringTable& table) {
    std::vector<std::uint8_t> out;
    const auto namespace_index =
        attribute.ns.empty() ? 0xFFFFFFFFU : table.intern(attribute.ns);
    const auto name_index = table.intern(attribute.name);

    append_u32(out, namespace_index);
    append_u32(out, name_index);
    if (attribute.kind == AxmlValueKind::String) {
        const auto value_index =
            attribute.explicit_string_index ? attribute.string_index
                                            : table.intern(attribute.string_value);
        append_u32(out, value_index);
        append_u16(out, 8);
        out.push_back(0);
        out.push_back(0x03U);
        append_u32(out, value_index);
    } else if (attribute.kind == AxmlValueKind::Reference) {
        append_u32(out, 0xFFFFFFFFU);
        append_u16(out, 8);
        out.push_back(0);
        out.push_back(0x01U);
        append_u32(out, static_cast<std::uint32_t>(attribute.int_value));
    } else {
        append_u32(out, 0xFFFFFFFFU);
        append_u16(out, 8);
        out.push_back(0);
        out.push_back(0x10U);
        append_u32(out, static_cast<std::uint32_t>(attribute.int_value));
    }
    return out;
}

inline void append_element(std::vector<std::uint8_t>& body, const AxmlElement& element,
                           StringTable& table) {
    std::vector<std::uint8_t> payload;
    append_u32(payload, 0);
    append_u32(payload, 0xFFFFFFFFU);
    append_u32(payload, 0xFFFFFFFFU);
    append_u32(payload, table.intern(element.name));
    append_u16(payload, 20);
    append_u16(payload, 20);
    append_u16(payload, static_cast<std::uint16_t>(element.attributes.size()));
    append_u16(payload, 0);
    append_u16(payload, 0);
    append_u16(payload, 0);

    for (const auto& attribute : element.attributes) {
        const auto encoded = build_attribute(attribute, table);
        payload.insert(payload.end(), encoded.begin(), encoded.end());
    }

    const auto start = make_chunk(0x0102U, 16U, payload);
    body.insert(body.end(), start.begin(), start.end());

    for (const auto& child : element.children) {
        append_element(body, child, table);
    }

    std::vector<std::uint8_t> end_payload;
    append_u32(end_payload, 0);
    append_u32(end_payload, 0xFFFFFFFFU);
    append_u32(end_payload, 0xFFFFFFFFU);
    append_u32(end_payload, table.intern(element.name));
    const auto end = make_chunk(0x0103U, 16U, end_payload);
    body.insert(body.end(), end.begin(), end.end());
}

} // namespace axml_detail

inline std::vector<std::uint8_t> build_axml(const AxmlElement& root,
                                            const AxmlOptions& options = {}) {
    using namespace axml_detail;

    StringTable table;
    std::map<std::uint32_t, std::uint32_t> resources;
    collect(root, table, resources);

    std::uint32_t namespace_uri = 0;
    std::uint32_t namespace_prefix = 0;
    if (options.include_namespace_chunks) {
        namespace_uri = table.intern("http://schemas.android.com/apk/res/android");
        namespace_prefix = table.intern("android");
    }

    std::vector<std::uint8_t> body;
    const auto pool = build_string_pool(table.values(), options.utf8_pool);
    body.insert(body.end(), pool.begin(), pool.end());

    if (options.include_resource_map) {
        const auto map = build_resource_map(table.values().size(), resources);
        body.insert(body.end(), map.begin(), map.end());
    }

    if (options.include_namespace_chunks) {
        std::vector<std::uint8_t> start_namespace;
        append_u32(start_namespace, 0);
        append_u32(start_namespace, 0xFFFFFFFFU);
        append_u32(start_namespace, namespace_prefix);
        append_u32(start_namespace, namespace_uri);
        const auto chunk = make_chunk(0x0100U, 16U, start_namespace);
        body.insert(body.end(), chunk.begin(), chunk.end());
    }

    append_element(body, root, table);

    if (options.include_namespace_chunks) {
        std::vector<std::uint8_t> end_namespace;
        append_u32(end_namespace, 0);
        append_u32(end_namespace, 0xFFFFFFFFU);
        append_u32(end_namespace, namespace_prefix);
        append_u32(end_namespace, namespace_uri);
        const auto chunk = make_chunk(0x0101U, 16U, end_namespace);
        body.insert(body.end(), chunk.begin(), chunk.end());
    }

    return make_chunk(0x0003U, 8U, body);
}

inline AxmlAttribute string_attribute(std::string name_space, std::string name,
                                      std::string value, std::uint32_t resource_id = 0) {
    AxmlAttribute attribute;
    attribute.ns = std::move(name_space);
    attribute.name = std::move(name);
    attribute.kind = AxmlValueKind::String;
    attribute.string_value = std::move(value);
    attribute.resource_id = resource_id;
    return attribute;
}

inline AxmlAttribute int_attribute(std::string name_space, std::string name,
                                   std::int32_t value, std::uint32_t resource_id = 0) {
    AxmlAttribute attribute;
    attribute.ns = std::move(name_space);
    attribute.name = std::move(name);
    attribute.kind = AxmlValueKind::Int;
    attribute.int_value = value;
    attribute.resource_id = resource_id;
    return attribute;
}

/// A `@...` typed resource reference. No raw string is written, which mirrors a
/// real manifest that points at a resource instead of a literal.
inline AxmlAttribute reference_attribute(std::string name_space, std::string name,
                                         std::uint32_t value, std::uint32_t resource_id = 0) {
    AxmlAttribute attribute;
    attribute.ns = std::move(name_space);
    attribute.name = std::move(name);
    attribute.kind = AxmlValueKind::Reference;
    attribute.int_value = static_cast<std::int32_t>(value);
    attribute.resource_id = resource_id;
    return attribute;
}

} // namespace veldroid::test
