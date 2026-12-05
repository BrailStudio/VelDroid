#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

namespace veldroid::graphics {

/// A frame-rate reading over a rolling time window.
struct FpsSample {
    /// False until at least two frames inside the window have distinct
    /// timestamps. The UI must show "not measured" rather than 0 FPS.
    bool measured = false;
    double fps = 0.0;
    std::size_t frames_in_window = 0;
    /// Time between the oldest and newest frame in the window.
    std::uint64_t span_ms = 0;
    /// Frames recorded since construction or the last reset, including frames
    /// that have left the window. Never used to compute the current rate.
    std::uint64_t total_frames = 0;
};

/// Measures presented frames with an injected clock.
///
/// The meter never invents a rate. A stalled stream becomes unmeasured as soon
/// as its last frames leave the window, and out-of-order timestamps are dropped
/// instead of producing a negative interval. The caller must record a frame only
/// after it was actually presented, not when it was submitted.
class FpsMeter {
public:
    explicit FpsMeter(std::uint64_t window_ms = 1'000);

    void record_frame(std::uint64_t now_ms);

    [[nodiscard]] FpsSample sample(std::uint64_t now_ms) const;

    void reset();

    [[nodiscard]] std::uint64_t total_frames() const;
    [[nodiscard]] std::uint64_t window_ms() const;

private:
    std::deque<std::uint64_t> frames_;
    std::uint64_t window_ms_ = 1'000;
    std::uint64_t total_frames_ = 0;
    std::optional<std::uint64_t> last_frame_ms_;
};

} // namespace veldroid::graphics
