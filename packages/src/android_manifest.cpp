#include "veldroid/packages/android_manifest.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace veldroid::packages {
namespace {

constexpr std::uint16_t kXmlChunkType = 0x0003U;
constexpr std::uint16_t kStringPoolChunkType = 0x0001U;
constexpr std::uint16_t kResourceMapChunkType = 0x0180U;
constexpr std::uint16_t kStartElementChunkType = 0x0102U;
constexpr std::uint16_t kEndElementChunkType = 0x0103U;
constexpr std::uint32_t kNoIndex = 0xFFFFFFFFU;
constexpr std::uint8_t kTypeReference = 0x01U;
constexpr std::uint8_t kTypeString = 0x03U;
constexpr std::uint8_t kTypeIntDec = 0x10U;
constexpr std::uint8_t kTypeIntHex = 0x11U;
constexpr std::size_t kMaxStrings = 200000;
constexpr std::size_t kMaxAttributes = 512;

struct Chunk {
    std::uint16_t type = 0;
    std::uint16_t header_size = 0;
    std::uint32_t size = 0;
    std::size_t offset = 0;
};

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

bool read_chunk(std::span<const std::uint8_t> data, std::size_t offset, Chunk& chunk,
                std::string& error) {
    if (offset > data.size() || data.size() - offset < 8) {
        error = "The binary XML document ended before a chunk header.";
        return false;
    }

    chunk.type = read_u16(&data[offset]);
    chunk.header_size = read_u16(&data[offset + 2]);
    chunk.size = read_u32(&data[offset + 4]);
    chunk.offset = offset;

    if (chunk.header_size < 8) {
        error = "A binary XML chunk has an invalid header size.";
        return false;
    }
    if (chunk.size < chunk.header_size || chunk.size > data.size() - offset) {
        error = "A binary XML chunk has an invalid size.";
        return false;
    }
    return true;
}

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

bool parse_resource_map(std::span<const std::uint8_t> data, const Chunk& chunk,
                        std::vector<std::uint32_t>& resource_ids, std::string& error) {
    if (chunk.header_size < 8) {
        error = "The resource map header is too small.";
        return false;
    }
    const std::size_t count = (chunk.size - chunk.header_size) / 4U;
    resource_ids.clear();
    resource_ids.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        resource_ids.push_back(
            read_u32(&data[chunk.offset + chunk.header_size + index * 4U]));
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
        error = "A binary XML string index is out of range.";
        return std::nullopt;
    }
    return strings[index];
}

struct Attribute {
    std::string ns;
    std::string name;
    std::optional<std::string> raw_value;
    std::uint8_t type = 0;
    std::uint32_t data = 0;
    std::uint32_t resource_id = 0;
};

bool parse_start_element(std::span<const std::uint8_t> data, const Chunk& chunk,
                         const std::vector<std::string>& strings,
                         const std::vector<std::uint32_t>& resource_ids, std::string& name,
                         std::vector<Attribute>& attributes, std::string& error) {
    if (chunk.header_size < 16) {
        error = "A start element chunk is too small.";
        return false;
    }

    const std::size_t end = chunk.offset + chunk.size;
    const std::size_t extension = chunk.offset + chunk.header_size;
    if (extension > end || end - extension < 20) {
        error = "A start element has no attribute extension.";
        return false;
    }

    const auto element_name = resolve_string_index(read_u32(&data[extension + 4]), strings,
                                                   error);
    if (!error.empty()) {
        return false;
    }
    if (!element_name.has_value()) {
        error = "A start element has no name.";
        return false;
    }
    name = *element_name;

    const std::uint16_t attribute_start = read_u16(&data[extension + 8]);
    const std::uint16_t attribute_size = read_u16(&data[extension + 10]);
    const std::uint16_t attribute_count = read_u16(&data[extension + 12]);

    if (attribute_count > kMaxAttributes) {
        error = "An element declares too many attributes.";
        return false;
    }
    if (attribute_count > 0 && (attribute_start < 20 || attribute_size < 20)) {
        error = "An element declares an invalid attribute offset or size.";
        return false;
    }

    const std::size_t attributes_begin = extension + attribute_start;
    const std::size_t payload = static_cast<std::size_t>(attribute_count) * attribute_size;
    if (attributes_begin > end || payload > end - attributes_begin) {
        error = "An element's attribute list is truncated.";
        return false;
    }

    attributes.clear();
    attributes.reserve(attribute_count);
    for (std::size_t index = 0; index < attribute_count; ++index) {
        const std::size_t base = attributes_begin + index * attribute_size;
        const std::uint32_t namespace_index = read_u32(&data[base]);
        const std::uint32_t name_index = read_u32(&data[base + 4]);
        const std::uint32_t raw_index = read_u32(&data[base + 8]);
        const std::uint16_t typed_size = read_u16(&data[base + 12]);
        const std::uint8_t type = data[base + 15];
        const std::uint32_t value = read_u32(&data[base + 16]);

        if (typed_size < 8) {
            error = "An element attribute has an invalid typed value.";
            return false;
        }

        Attribute attribute;
        attribute.type = type;
        attribute.data = value;

        const auto namespace_uri =
            resolve_string_index(namespace_index, strings, error);
        if (!error.empty()) {
            return false;
        }
        if (namespace_uri.has_value()) {
            attribute.ns = *namespace_uri;
        }

        const auto attribute_name = resolve_string_index(name_index, strings, error);
        if (!error.empty()) {
            return false;
        }
        if (attribute_name.has_value()) {
            attribute.name = *attribute_name;
        }

        attribute.raw_value = resolve_string_index(raw_index, strings, error);
        if (!error.empty()) {
            return false;
        }

        if (name_index != kNoIndex && name_index < resource_ids.size()) {
            attribute.resource_id = resource_ids[name_index];
        }

        if (type == kTypeString) {
            if (value >= strings.size()) {
                error = "An attribute string value index is out of range.";
                return false;
            }
        }

        attributes.push_back(std::move(attribute));
    }
    return true;
}

bool is_android_attribute(const Attribute& attribute, std::string_view name,
                          std::uint32_t resource_id) {
    if (attribute.resource_id == resource_id) {
        return true;
    }
    return std::string_view(attribute.name) == name &&
           std::string_view(attribute.ns) == kAndroidNamespace;
}

std::optional<std::string> attribute_string(const Attribute& attribute,
                                            const std::vector<std::string>& strings) {
    if (attribute.type == kTypeString) {
        return strings[attribute.data];
    }
    return attribute.raw_value;
}

std::optional<std::int32_t> attribute_int(const Attribute& attribute) {
    if (attribute.type == kTypeIntDec || attribute.type == kTypeIntHex) {
        return static_cast<std::int32_t>(attribute.data);
    }
    return std::nullopt;
}

void read_sdk_attribute(const Attribute& attribute, SdkVersion& target,
                        const std::vector<std::string>& strings,
                        std::vector<std::string>& warnings, std::string_view label) {
    if (const auto value = attribute_int(attribute); value.has_value()) {
        if (*value < 0) {
            warnings.push_back(std::string(label) + " is negative and was ignored.");
            return;
        }
        target.api_level = *value;
        target.codename.clear();
        return;
    }

    if (attribute.type == kTypeString) {
        target.codename = strings[attribute.data];
        target.api_level.reset();
        if (target.codename.empty()) {
            warnings.push_back(std::string(label) + " is empty and was ignored.");
        }
        return;
    }

    std::string hint = " is not an integer or codename and was ignored.";
    if (attribute.type == kTypeReference) {
        hint = " is a resource reference and could not be resolved.";
    }
    warnings.push_back(std::string(label) + hint);
}

void apply_manifest_attributes(const std::vector<Attribute>& attributes,
                               const std::vector<std::string>& strings,
                               ManifestInfo& manifest,
                               std::vector<std::string>& warnings) {
    for (const auto& attribute : attributes) {
        if (attribute.ns.empty() && attribute.name == "package") {
            if (const auto value = attribute_string(attribute, strings); value.has_value()) {
                manifest.package_name = *value;
            }
        } else if (attribute.ns.empty() && attribute.name == "split") {
            if (const auto value = attribute_string(attribute, strings); value.has_value()) {
                manifest.split = *value;
            }
        } else if (is_android_attribute(attribute, "versionCode", kAndroidAttrVersionCode)) {
            if (const auto value = attribute_int(attribute); value.has_value()) {
                if (*value < 0) {
                    warnings.push_back("versionCode is negative and was ignored.");
                } else {
                    manifest.version_code = *value;
                }
            } else {
                warnings.push_back("versionCode is not an integer and was ignored.");
            }
        } else if (is_android_attribute(attribute, "versionName", kAndroidAttrVersionName)) {
            if (const auto value = attribute_string(attribute, strings); value.has_value()) {
                manifest.version_name = *value;
            } else {
                warnings.push_back("versionName could not be resolved and was ignored.");
            }
        }
    }
}

void apply_uses_sdk_attributes(const std::vector<Attribute>& attributes,
                               const std::vector<std::string>& strings,
                               ManifestInfo& manifest,
                               std::vector<std::string>& warnings) {
    for (const auto& attribute : attributes) {
        if (is_android_attribute(attribute, "minSdkVersion", kAndroidAttrMinSdkVersion)) {
            read_sdk_attribute(attribute, manifest.min_sdk, strings, warnings, "minSdkVersion");
        } else if (is_android_attribute(attribute, "targetSdkVersion",
                                        kAndroidAttrTargetSdkVersion)) {
            read_sdk_attribute(attribute, manifest.target_sdk, strings, warnings,
                               "targetSdkVersion");
        }
    }
}

void apply_application_attributes(const std::vector<Attribute>& attributes,
                                  const std::vector<std::string>& strings,
                                  ManifestInfo& manifest,
                                  std::vector<std::string>& warnings) {
    for (const auto& attribute : attributes) {
        if (!is_android_attribute(attribute, "label", kAndroidAttrLabel)) {
            continue;
        }
        if (attribute.type == kTypeString) {
            manifest.label = strings[attribute.data];
            if (manifest.label.empty()) {
                warnings.push_back("The application label is empty and was ignored.");
            }
        } else if (attribute.type == kTypeReference) {
            warnings.push_back(
                "The application label is a resource reference and could not be resolved.");
        } else {
            warnings.push_back("The application label is not a string and was ignored.");
        }
    }
}

bool valid_package_name(std::string_view name, std::string& error) {
    if (name.empty()) {
        error = "The manifest declares no package name.";
        return false;
    }
    if (name.size() > 255) {
        error = "The manifest package name is longer than 255 characters.";
        return false;
    }
    for (const char character : name) {
        const auto value = static_cast<unsigned char>(character);
        const bool allowed = (value >= static_cast<unsigned char>('a') &&
                              value <= static_cast<unsigned char>('z')) ||
                             (value >= static_cast<unsigned char>('A') &&
                              value <= static_cast<unsigned char>('Z')) ||
                             (value >= static_cast<unsigned char>('0') &&
                              value <= static_cast<unsigned char>('9')) ||
                             value == static_cast<unsigned char>('_') ||
                             value == static_cast<unsigned char>('.');
        if (!allowed) {
            error = "The manifest package name contains unsupported characters.";
            return false;
        }
    }
    return true;
}

} // namespace

ManifestParseResult parse_android_manifest(std::span<const std::uint8_t> bytes) {
    ManifestParseResult result;
    if (bytes.size() < 8) {
        result.error = "The document is too small to be Android binary XML.";
        return result;
    }

    Chunk document;
    if (!read_chunk(bytes, 0, document, result.error)) {
        return result;
    }
    if (document.type != kXmlChunkType) {
        result.error = "The document is not Android binary XML.";
        return result;
    }

    const std::span<const std::uint8_t> xml = bytes.first(document.size);
    std::vector<std::string> strings;
    std::vector<std::uint32_t> resource_ids;
    bool have_strings = false;
    bool found_manifest = false;
    bool found_uses_sdk = false;
    int depth = 0;

    std::size_t position = document.header_size;
    while (position < xml.size()) {
        Chunk chunk;
        if (!read_chunk(xml, position, chunk, result.error)) {
            return result;
        }

        if (chunk.type == kStringPoolChunkType) {
            if (have_strings) {
                result.error = "The document contains more than one string pool.";
                return result;
            }
            if (!parse_string_pool(xml, chunk, strings, result.error)) {
                return result;
            }
            have_strings = true;
        } else if (chunk.type == kResourceMapChunkType) {
            if (!parse_resource_map(xml, chunk, resource_ids, result.error)) {
                return result;
            }
        } else if (chunk.type == kStartElementChunkType) {
            if (!have_strings) {
                result.error = "An element appears before the string pool.";
                return result;
            }

            std::string name;
            std::vector<Attribute> attributes;
            if (!parse_start_element(xml, chunk, strings, resource_ids, name, attributes,
                                     result.error)) {
                return result;
            }

            if (depth == 0) {
                if (name != "manifest") {
                    result.error = "The root element is <" + name + ">, not <manifest>.";
                    return result;
                }
                found_manifest = true;
                apply_manifest_attributes(attributes, strings, result.manifest, result.warnings);
            } else if (name == "uses-sdk") {
                if (found_uses_sdk) {
                    result.warnings.push_back(
                        "More than one uses-sdk element was found; later values win.");
                }
                found_uses_sdk = true;
                apply_uses_sdk_attributes(attributes, strings, result.manifest, result.warnings);
            } else if (name == "application" && depth == 1) {
                apply_application_attributes(attributes, strings, result.manifest,
                                             result.warnings);
            }
            ++depth;
        } else if (chunk.type == kEndElementChunkType) {
            if (depth <= 0) {
                result.error = "The document contains an unbalanced end element.";
                return result;
            }
            --depth;
        }

        position += chunk.size;
    }

    if (!found_manifest) {
        result.error = "The document contains no manifest element.";
        return result;
    }
    if (depth != 0) {
        result.error = "The document has unbalanced start and end elements.";
        return result;
    }
    if (!valid_package_name(result.manifest.package_name, result.error)) {
        return result;
    }

    result.ok = true;
    return result;
}

} // namespace veldroid::packages
