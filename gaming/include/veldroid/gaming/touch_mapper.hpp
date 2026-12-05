#pragma once

#include "veldroid/gaming/keymap_profile.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace veldroid::gaming {

enum class TouchPhase {
    Down,
    Move,
    Up,
};

/// One injected touch sample in guest pixels, ready for the guest transport.
/// `control_id` is host-side provenance for debugging and the overlay; it is not
/// part of the wire format.
struct TouchEvent {
    TouchPhase phase = TouchPhase::Down;
    int pointer_id = 0;
    int x = 0;
    int y = 0;
    std::uint64_t timestamp_ms = 0;
    std::string control_id;
};

struct TouchMapperPolicy {
    /// Android supports more, but a bounded pool keeps allocation and diagnostics
    /// predictable. Presses beyond the cap are dropped, never queued.
    int max_pointers = 10;
    /// A swipe is scripted: down at the start, move at this duration, up one
    /// display frame later. The schema has no distance/duration fields yet, so
    /// the control size is the travel distance.
    std::uint64_t swipe_duration_ms = 180;
    std::uint64_t swipe_release_delay_ms = 16;
    double swipe_distance_scale = 1.0;
    /// Protects against a long host stall turning into a burst of hundreds of
    /// repeated taps. When the cap is reached the schedule resynchronises.
    int max_repeat_pulses_per_tick = 8;
};

/// Translates normalized keymap controls into deterministic touch samples.
///
/// The mapper is fed logical key events (names as stored in the profile), mouse
/// motion in guest pixels, and a monotonic millisecond clock. It never reads a
/// clock, sleeps or starts a thread. Gesture timing is based on elapsed
/// milliseconds, so a 30 FPS and a 144 FPS caller produce the same taps.
///
/// Mapping conventions, until the keymap schema grows dedicated fields:
/// - Tap / Fire / Aim: primary key down holds one touch until key up.
/// - Repeated tap: key down holds a touch and emits up/down pulses at
///   `repeat_interval_ms`, measured from absolute time.
/// - D-pad: up/down/left/right keys combine into one touch inside the control's
///   radius; releasing every direction lifts it.
/// - Joystick: the primary key holds a touch at the centre; mouse motion while
///   it is held moves the stick, honours `dead_zone`, and is clamped to the
///   control radius. The most recently activated joystick receives motion.
/// - Swipe: a directional binding (`up`/`down`/`left`/`right`, or `primary`
///   meaning up) performs a scripted swipe across `size`, using the policy
///   duration. Key release does not cancel a swipe already in flight.
/// - Shooting mode: the activation key creates a dedicated aim touch at the
///   first Aim control (or screen centre) and routes mouse motion to it with
///   the profile sensitivity and inversion. The release key or releasing the
///   activation key ends the mode. Aim motion takes precedence over joysticks.
///
/// Unsupported control types (zoom, tilt, combo, macro, custom) are ignored
/// rather than approximated. Missing bindings are ignored. Key names are
/// case-sensitive; the platform input layer is responsible for normalisation.
class TouchMapper {
public:
    TouchMapper(KeymapProfile profile, int screen_width, int screen_height,
                TouchMapperPolicy policy = {});

    /// Applies a new guest resolution and returns Move events for held pointers
    /// so a resolution change cannot leave a touch at stale pixels.
    [[nodiscard]] std::vector<TouchEvent> set_resolution(int screen_width, int screen_height,
                                                         std::uint64_t now_ms);

    [[nodiscard]] int screen_width() const;
    [[nodiscard]] int screen_height() const;

    [[nodiscard]] std::vector<TouchEvent> key_down(std::string_view key,
                                                   std::uint64_t now_ms);
    [[nodiscard]] std::vector<TouchEvent> key_up(std::string_view key,
                                                 std::uint64_t now_ms);

    /// Mouse motion in guest pixels. Consumed by shooting mode first, otherwise
    /// by the most recently activated joystick. Ignored when neither applies.
    [[nodiscard]] std::vector<TouchEvent> mouse_move(double dx, double dy,
                                                     std::uint64_t now_ms);

    /// Advances scripted swipes and repeated taps. Call once per frame; the
    /// result depends on `now_ms`, not on how often this is called.
    [[nodiscard]] std::vector<TouchEvent> tick(std::uint64_t now_ms);

    /// Lifts every touch. Must be called on focus loss, capture release and
    /// session end so the guest cannot keep a stuck finger.
    [[nodiscard]] std::vector<TouchEvent> release_all(std::uint64_t now_ms);

    [[nodiscard]] bool shooting_mode_active() const;
    [[nodiscard]] std::size_t active_pointer_count() const;
    [[nodiscard]] bool is_control_active(std::string_view control_id) const;
    [[nodiscard]] const KeymapProfile& profile() const;

private:
    struct BindingRef {
        std::size_t control = 0;
        std::string role;
    };

    struct ActivePointer {
        int id = 0;
        std::size_t control = 0;
        ControlType type = ControlType::Tap;
        std::string control_id;
        double norm_x = 0.0;
        double norm_y = 0.0;
        /// Offset from the control centre for D-pad and joystick pointers.
        double offset_x = 0.0;
        double offset_y = 0.0;
        int last_x = 0;
        int last_y = 0;
        std::uint64_t next_repeat_ms = 0;
    };

    struct DpadState {
        bool up = false;
        bool down = false;
        bool left = false;
        bool right = false;
    };

    struct AxisState {
        double x = 0.0;
        double y = 0.0;
    };

    struct PendingSwipe {
        int pointer = 0;
        double end_x = 0.0;
        double end_y = 0.0;
        std::uint64_t move_at_ms = 0;
        std::uint64_t up_at_ms = 0;
        bool moved = false;
    };

    void index_bindings();
    void press_binding(const BindingRef& ref, std::uint64_t now_ms,
                       std::vector<TouchEvent>& events);
    void release_binding(const BindingRef& ref, std::uint64_t now_ms,
                         std::vector<TouchEvent>& events);

    [[nodiscard]] int allocate_pointer();
    [[nodiscard]] std::optional<std::size_t> aim_control() const;

    void attach_absolute(std::size_t control, double norm_x, double norm_y,
                         std::uint64_t now_ms, std::vector<TouchEvent>& events);
    void attach_analog(std::size_t control, std::uint64_t now_ms,
                       std::vector<TouchEvent>& events);
    void lift_control(std::size_t control, std::uint64_t now_ms,
                      std::vector<TouchEvent>& events);

    void update_dpad(std::size_t control, std::uint64_t now_ms,
                     std::vector<TouchEvent>& events);
    void steer_joystick(std::uint64_t now_ms, double dx, double dy,
                        std::vector<TouchEvent>& events);
    void start_swipe(std::size_t control, const std::string& role, std::uint64_t now_ms,
                     std::vector<TouchEvent>& events);
    void start_shooting(std::uint64_t now_ms, std::vector<TouchEvent>& events);
    void stop_shooting(std::uint64_t now_ms, std::vector<TouchEvent>& events);

    void emit_down(ActivePointer& pointer, std::uint64_t now_ms,
                   std::vector<TouchEvent>& events);
    void emit_move(ActivePointer& pointer, std::uint64_t now_ms,
                   std::vector<TouchEvent>& events);
    void emit_up(ActivePointer& pointer, std::uint64_t now_ms,
                 std::vector<TouchEvent>& events);

    [[nodiscard]] TouchEvent make_event(TouchPhase phase, const ActivePointer& pointer,
                                        std::uint64_t now_ms) const;
    [[nodiscard]] std::pair<int, int> pixel_position(const ActivePointer& pointer) const;
    void apply_position(ActivePointer& pointer) const;

    KeymapProfile profile_;
    TouchMapperPolicy policy_;
    int screen_width_ = 1;
    int screen_height_ = 1;

    std::map<std::string, std::vector<BindingRef>> bindings_;
    std::set<std::string> pressed_keys_;
    std::map<int, ActivePointer> pointers_;
    std::map<std::size_t, int> pointer_by_control_;
    std::map<std::size_t, DpadState> dpad_;
    std::map<std::size_t, AxisState> joystick_;
    std::vector<PendingSwipe> swipes_;

    std::optional<std::size_t> active_joystick_;

    bool shooting_active_ = false;
    int shooting_pointer_ = -1;
};

} // namespace veldroid::gaming
