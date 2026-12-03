#include "veldroid/graphics/renderer_manager.hpp"

#include <algorithm>

namespace veldroid::graphics {

namespace {

const std::vector<RendererInfo>& static_catalog() {
    static const std::vector<RendererInfo> catalog = {
        {RendererKind::Gfxstream, "gfxstream",
         "GPU command forwarding through gfxstream. Candidate; not yet validated on Windows.",
         true, false},
        {RendererKind::Virgl, "VirGL",
         "OpenGL passthrough over VirtIO GPU. Candidate; not yet validated on Windows.", true,
         false},
        {RendererKind::VirtioGpu, "VirtIO GPU (2D)",
         "Virtual 2D framebuffer. Provides no OpenGL ES acceleration for Android apps.", false,
         true},
        {RendererKind::Angle, "ANGLE",
         "OpenGL ES translated to Direct3D 11. Stable for simple apps; gaming performance is "
         "unproven.",
         true, false},
        {RendererKind::Software, "Software rasterizer",
         "CPU rendering inside the guest. The guaranteed fallback; no GPU acceleration.", false,
         true},
    };
    return catalog;
}

const RendererInfo& info_for(RendererKind kind) {
    const auto& catalog = static_catalog();
    const auto it = std::find_if(catalog.begin(), catalog.end(),
                                 [kind](const RendererInfo& info) { return info.kind == kind; });
    // RendererKind is exhaustive, so the fallback is unreachable in practice.
    return it != catalog.end() ? *it : catalog.back();
}

} // namespace

std::string to_string(RendererKind kind) {
    switch (kind) {
    case RendererKind::Gfxstream:
        return "gfxstream";
    case RendererKind::Virgl:
        return "virgl";
    case RendererKind::VirtioGpu:
        return "virtio_gpu";
    case RendererKind::Angle:
        return "angle";
    case RendererKind::Software:
        return "software";
    }
    return "unknown";
}

std::optional<RendererKind> renderer_kind_from_string(std::string_view value) {
    if (value == "gfxstream") {
        return RendererKind::Gfxstream;
    }
    if (value == "virgl") {
        return RendererKind::Virgl;
    }
    if (value == "virtio_gpu") {
        return RendererKind::VirtioGpu;
    }
    if (value == "angle") {
        return RendererKind::Angle;
    }
    if (value == "software") {
        return RendererKind::Software;
    }
    return std::nullopt;
}

const std::vector<RendererInfo>& RendererManager::catalog() {
    return static_catalog();
}

RendererManager::RendererManager() {
    for (const auto& info : static_catalog()) {
        availability_[info.kind] = info.kind == RendererKind::Software;
    }
}

void RendererManager::set_available(RendererKind kind, bool available) {
    availability_[kind] = available;
}

bool RendererManager::is_available(RendererKind kind) const {
    const auto it = availability_.find(kind);
    return it != availability_.end() && it->second;
}

RendererSelection RendererManager::select(std::string_view preference) const {
    if (preference.empty() || preference == "auto") {
        for (const auto& info : static_catalog()) {
            if (is_available(info.kind) && info.hardware_accelerated) {
                return RendererSelection{info, true, {}};
            }
        }
        for (const auto& info : static_catalog()) {
            if (is_available(info.kind)) {
                return RendererSelection{info, true, {}};
            }
        }
        // Software is always available by contract; this keeps the function total.
        return RendererSelection{info_for(RendererKind::Software), true, {}};
    }

    const auto requested = renderer_kind_from_string(preference);
    if (!requested.has_value()) {
        const auto fallback = select("auto");
        return RendererSelection{fallback.renderer, false,
                                 "Unknown renderer preference '" + std::string(preference) +
                                     "'; VelDroid selected the best available renderer instead."};
    }

    if (is_available(*requested)) {
        return RendererSelection{info_for(*requested), true, {}};
    }

    const auto fallback = select("auto");
    return RendererSelection{fallback.renderer, false,
                             "'" + std::string(preference) +
                                 "' is not available on this build. The active renderer is " +
                                 fallback.renderer.name + "."};
}

std::string active_renderer_label(const RendererSelection& selection) {
    std::string label = selection.renderer.name;
    if (selection.renderer.hardware_accelerated) {
        label += selection.renderer.validated_on_windows ? " (GPU acceleration, validated)"
                                                         : " (GPU acceleration, unvalidated)";
    } else {
        label += " (no GPU acceleration)";
    }
    return label;
}

} // namespace veldroid::graphics
