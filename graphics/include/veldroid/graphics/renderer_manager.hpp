#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace veldroid::graphics {

/// Candidate renderers, in decreasing order of preference for "auto". Only
/// Software is available in this build; the others become selectable when the
/// proof of concept proves them on Windows.
enum class RendererKind {
    Gfxstream,
    Virgl,
    VirtioGpu,
    Angle,
    Software,
};

struct RendererInfo {
    RendererKind kind = RendererKind::Software;
    std::string name;
    std::string description;
    bool hardware_accelerated = false;
    /// True only after a documented pass on the Windows test matrix.
    bool validated_on_windows = false;
};

[[nodiscard]] std::string to_string(RendererKind kind);
[[nodiscard]] std::optional<RendererKind> renderer_kind_from_string(std::string_view value);

struct RendererSelection {
    RendererInfo renderer;
    /// False when the preference could not be honoured and a fallback was used.
    bool preference_honoured = true;
    /// Plain-language explanation for the UI; empty when there is nothing to say.
    std::string note;
};

class RendererManager {
public:
    RendererManager();

    void set_available(RendererKind kind, bool available);
    [[nodiscard]] bool is_available(RendererKind kind) const;

    /// Selects a renderer for a preference string ("auto", "gfxstream", ...).
    /// Unknown or unavailable preferences fall back with an explanatory note.
    /// Never reports software rendering as hardware acceleration.
    [[nodiscard]] RendererSelection select(std::string_view preference) const;

    [[nodiscard]] static const std::vector<RendererInfo>& catalog();

private:
    std::map<RendererKind, bool> availability_;
};

/// A single-line label suitable for the performance dashboard, e.g.
/// "Software rasterizer (no GPU acceleration)".
[[nodiscard]] std::string active_renderer_label(const RendererSelection& selection);

} // namespace veldroid::graphics
