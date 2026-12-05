#include "veldroid/graphics/fps_meter.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace graphics = veldroid::graphics;

TEST(FpsMeter, StartsUnmeasured) {
    graphics::FpsMeter meter;
    const auto sample = meter.sample(0);

    EXPECT_FALSE(sample.measured);
    EXPECT_EQ(sample.fps, 0.0);
    EXPECT_EQ(sample.frames_in_window, 0U);
    EXPECT_EQ(sample.total_frames, 0U);
}

TEST(FpsMeter, OneFrameCannotProduceARate) {
    graphics::FpsMeter meter;
    meter.record_frame(100);

    const auto sample = meter.sample(100);
    EXPECT_FALSE(sample.measured);
    EXPECT_EQ(sample.frames_in_window, 1U);
    EXPECT_EQ(sample.total_frames, 1U);
}

TEST(FpsMeter, TwoFramesProduceTheIntervalRate) {
    graphics::FpsMeter meter;
    meter.record_frame(0);
    meter.record_frame(16);

    const auto sample = meter.sample(16);
    ASSERT_TRUE(sample.measured);
    EXPECT_DOUBLE_EQ(sample.fps, 62.5);
    EXPECT_EQ(sample.span_ms, 16U);
}

TEST(FpsMeter, SteadyFramesProduceTheExpectedRate) {
    graphics::FpsMeter meter;
    for (std::uint64_t ms = 0; ms <= 1'000; ms += 100) {
        meter.record_frame(ms);
    }

    const auto sample = meter.sample(1'000);
    ASSERT_TRUE(sample.measured);
    EXPECT_DOUBLE_EQ(sample.fps, 10.0);
    EXPECT_EQ(sample.frames_in_window, 11U);
    EXPECT_EQ(sample.span_ms, 1'000U);
    EXPECT_EQ(sample.total_frames, 11U);
}

TEST(FpsMeter, TheWindowSlidesForward) {
    graphics::FpsMeter meter;
    for (std::uint64_t ms = 0; ms <= 1'000; ms += 100) {
        meter.record_frame(ms);
    }

    const auto sample = meter.sample(1'500);
    ASSERT_TRUE(sample.measured);
    EXPECT_EQ(sample.frames_in_window, 6U);
    EXPECT_EQ(sample.span_ms, 500U);
    EXPECT_DOUBLE_EQ(sample.fps, 10.0);
}

TEST(FpsMeter, AStalledStreamBecomesUnmeasured) {
    graphics::FpsMeter meter;
    for (std::uint64_t ms = 0; ms <= 1'000; ms += 100) {
        meter.record_frame(ms);
    }

    const auto sample = meter.sample(3'000);
    EXPECT_FALSE(sample.measured);
    EXPECT_EQ(sample.fps, 0.0);
    EXPECT_EQ(sample.frames_in_window, 0U);
    EXPECT_EQ(sample.total_frames, 11U);
}

TEST(FpsMeter, ABackwardsTimestampIsDropped) {
    graphics::FpsMeter meter;
    meter.record_frame(100);
    meter.record_frame(50);

    EXPECT_EQ(meter.total_frames(), 1U);

    meter.record_frame(200);
    const auto sample = meter.sample(200);
    ASSERT_TRUE(sample.measured);
    EXPECT_DOUBLE_EQ(sample.fps, 10.0);
    EXPECT_EQ(meter.total_frames(), 2U);
}

TEST(FpsMeter, EqualTimestampsCannotProduceARate) {
    graphics::FpsMeter meter;
    meter.record_frame(0);
    meter.record_frame(0);

    const auto sample = meter.sample(0);
    EXPECT_FALSE(sample.measured);
    EXPECT_EQ(sample.frames_in_window, 2U);
}

TEST(FpsMeter, ACustomWindowIsHonoured) {
    graphics::FpsMeter meter(500);
    EXPECT_EQ(meter.window_ms(), 500U);

    for (std::uint64_t ms = 0; ms <= 1'000; ms += 100) {
        meter.record_frame(ms);
    }

    const auto sample = meter.sample(1'000);
    ASSERT_TRUE(sample.measured);
    EXPECT_EQ(sample.frames_in_window, 6U);
    EXPECT_DOUBLE_EQ(sample.fps, 10.0);
}

TEST(FpsMeter, AZeroWindowFallsBackToTheSmallestUsefulWindow) {
    graphics::FpsMeter meter(0);
    EXPECT_EQ(meter.window_ms(), 1U);
}

TEST(FpsMeter, ResetClearsHistoryButNotTheConfiguration) {
    graphics::FpsMeter meter(750);
    meter.record_frame(0);
    meter.record_frame(100);

    meter.reset();

    EXPECT_EQ(meter.total_frames(), 0U);
    EXPECT_EQ(meter.window_ms(), 750U);
    const auto sample = meter.sample(100);
    EXPECT_FALSE(sample.measured);
}
