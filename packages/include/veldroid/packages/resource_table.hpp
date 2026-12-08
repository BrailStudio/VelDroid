#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace veldroid::packages {

/// Best-effort lookup of a string resource from a compiled `resources.arsc`.
///
/// Only `TYPE_STRING` entries in the default configuration (or the first other
/// configuration when no default exists) are resolved. References to other
/// resources, complex (map) entries and 32-bit values are reported as
/// unresolved instead of being guessed at.
///
/// The input is untrusted: chunk sizes, entry counts, offsets and string indices
/// are bounds checked. A malformed table never resolves a value.
struct ResourceStringLookup {
    bool resolved = false;
    std::string value;
    /// Human-readable reason when `resolved` is false; empty when a table that
    /// parsed correctly simply has no entry for the id.
    std::string error;
};

[[nodiscard]] ResourceStringLookup resolve_string_resource(
    std::span<const std::uint8_t> table, std::uint32_t resource_id);

} // namespace veldroid::packages
