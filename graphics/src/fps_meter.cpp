#include "veldroid/graphics/fps_meter.hpp"

namespace veldroid::graphics {
namespace {

std::uint64_t window_start(std::uint64_t now_ms, std::uint64_t window_ms) {
    return now_ms > window_ms ? now_ms - window_ms : 0;
}

} // namespace

FpsMeter::FpsMeter(std::uint64_t window_ms)
    : window_ms_(window_ms == 0 ? 1 : window_ms) {}

void FpsMeter::record_frame(std::uint64_t now_ms) {
    if (last_frame_ms_.has_value() && now_ms < *last_frame_ms_) {
        // A backwards clock cannot produce a meaningful interval. Drop the
        // sample instead of counting it with a negative frame time.
        return;
    }

    const auto cutoff = window_start(now_ms, window_ms_);
    while (!frames_.empty() && frames_.front() < cutoff) {
        frames_.pop_front();
    }

    frames_.push_back(now_ms);
    last_frame_ms_ = now_ms;
    ++total_frames_;
}

FpsSample FpsMeter::sample(std::uint64_t now_ms) const {
    FpsSample result;
    result.total_frames = total_frames_;

    const auto cutoff = window_start(now_ms, window_ms_);
    std::uint64_t oldest = 0;
    std::uint64_t newest = 0;

    for (auto it = frames_.rbegin(); it != frames_.rend(); ++it) {
        if (*it < cutoff) {
            break;
        }
        ++result.frames_in_window;
        oldest = *it;
        if (result.frames_in_window == 1) {
            newest = *it;
        }
    }

    if (result.frames_in_window < 2 || newest <= oldest) {
        return result;
    }

    result.span_ms = newest - oldest;
    result.fps = static_cast<double>(result.frames_in_window - 1) * 1'000.0 /
                 static_cast<double>(result.span_ms);
    result.measured = true;
    return result;
}

void FpsMeter::reset() {
    frames_.clear();
    total_frames_ = 0;
    last_frame_ms_.reset();
}

std::uint64_t FpsMeter::total_frames() const {
    return total_frames_;
}

std::uint64_t FpsMeter::window_ms() const {
    return window_ms_;
}

} // namespace veldroid::graphics
