#include "veldroid/graphics/renderer_manager.hpp"

#include <gtest/gtest.h>

using veldroid::graphics::RendererKind;
using veldroid::graphics::RendererManager;
using veldroid::graphics::active_renderer_label;

TEST(RendererManager, DefaultsToSoftwareUntilABridgeIsValidated) {
    const RendererManager manager;

    EXPECT_TRUE(manager.is_available(RendererKind::Software));
    EXPECT_FALSE(manager.is_available(RendererKind::Gfxstream));

    const auto selection = manager.select("auto");
    EXPECT_EQ(selection.renderer.kind, RendererKind::Software);
    EXPECT_FALSE(selection.renderer.hardware_accelerated);
    EXPECT_TRUE(selection.preference_honoured);
}

TEST(RendererManager, SoftwareLabelNeverClaimsAcceleration) {
    const RendererManager manager;
    const auto label = active_renderer_label(manager.select("auto"));

    EXPECT_NE(label.find("no GPU acceleration"), std::string::npos);
    EXPECT_EQ(label.find("GPU acceleration,"), std::string::npos);
}

TEST(RendererManager, PrefersHardwareRendererWhenMarkedAvailable) {
    RendererManager manager;
    manager.set_available(RendererKind::Gfxstream, true);

    const auto selection = manager.select("auto");
    EXPECT_EQ(selection.renderer.kind, RendererKind::Gfxstream);
    EXPECT_TRUE(selection.renderer.hardware_accelerated);
    EXPECT_FALSE(selection.renderer.validated_on_windows);

    const auto label = active_renderer_label(selection);
    EXPECT_NE(label.find("GPU acceleration, unvalidated"), std::string::npos);
}

TEST(RendererManager, UnavailablePreferenceFallsBackWithExplanation) {
    const RendererManager manager;
    const auto selection = manager.select("virgl");

    EXPECT_EQ(selection.renderer.kind, RendererKind::Software);
    EXPECT_FALSE(selection.preference_honoured);
    EXPECT_FALSE(selection.note.empty());
}

TEST(RendererManager, UnknownPreferenceFallsBackWithExplanation) {
    const RendererManager manager;
    const auto selection = manager.select("magic_renderer");

    EXPECT_EQ(selection.renderer.kind, RendererKind::Software);
    EXPECT_FALSE(selection.preference_honoured);
    EXPECT_NE(selection.note.find("magic_renderer"), std::string::npos);
}

TEST(RendererManager, ExplicitSoftwareSelectionIsHonoured) {
    RendererManager manager;
    manager.set_available(RendererKind::Gfxstream, true);

    const auto selection = manager.select("software");
    EXPECT_EQ(selection.renderer.kind, RendererKind::Software);
    EXPECT_TRUE(selection.preference_honoured);
    EXPECT_FALSE(selection.renderer.hardware_accelerated);
}

TEST(RendererManager, CatalogDescribesEveryKind) {
    const auto& catalog = RendererManager::catalog();
    EXPECT_EQ(catalog.size(), 5U);
    for (const auto& renderer : catalog) {
        EXPECT_FALSE(renderer.name.empty());
        EXPECT_FALSE(renderer.description.empty());
    }
}
