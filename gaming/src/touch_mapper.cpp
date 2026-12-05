#include "veldroid/gaming/touch_mapper.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace veldroid::gaming {
namespace {

constexpr double kMinCoordinate = 0.0;
constexpr double kMaxCoordinate = 1.0;

double clamp_unit(double value) {
    return std::clamp(value, kMinCoordinate, kMaxCoordinate);
}

int pixel_for(double normalized, int extent) {
    if (extent <= 1) {
        return 0;
    }
    return static_cast<int>(std::lround(clamp_unit(normalized) *
                                        static_cast<double>(extent - 1)));
}

std::uint64_t repeat_interval_ms(const Control& control) {
    const double interval = std::max(16.0, control.repeat_interval_ms);
    return static_cast<std::uint64_t>(std::llround(interval));
}

} // namespace

TouchMapper::TouchMapper(KeymapProfile profile, int screen_width, int screen_height,
                         TouchMapperPolicy policy)
    : profile_(std::move(profile)),
      policy_(policy),
      screen_width_(std::max(1, screen_width)),
      screen_height_(std::max(1, screen_height)) {
    if (policy_.max_pointers < 1) {
        policy_.max_pointers = 1;
    }
    if (policy_.max_repeat_pulses_per_tick < 1) {
        policy_.max_repeat_pulses_per_tick = 1;
    }
    index_bindings();
}

void TouchMapper::index_bindings() {
    bindings_.clear();
    for (std::size_t index = 0; index < profile_.controls.size(); ++index) {
        const auto& control = profile_.controls[index];
        for (const auto& [role, key] : control.bindings) {
            if (!key.empty()) {
                bindings_[key].push_back(BindingRef{index, role});
            }
        }
    }
}

std::vector<TouchEvent> TouchMapper::set_resolution(int screen_width, int screen_height,
                                                    std::uint64_t now_ms) {
    screen_width_ = std::max(1, screen_width);
    screen_height_ = std::max(1, screen_height);

    std::vector<TouchEvent> events;
    for (auto& entry : pointers_) {
        auto& pointer = entry.second;
        const auto [x, y] = pixel_position(pointer);
        if (x == pointer.last_x && y == pointer.last_y) {
            continue;
        }
        events.push_back(make_event(TouchPhase::Move, pointer, now_ms));
        pointer.last_x = x;
        pointer.last_y = y;
    }
    return events;
}

int TouchMapper::screen_width() const { return screen_width_; }

int TouchMapper::screen_height() const { return screen_height_; }

std::vector<TouchEvent> TouchMapper::key_down(std::string_view key, std::uint64_t now_ms) {
    std::vector<TouchEvent> events;
    if (key.empty()) {
        return events;
    }

    const std::string name(key);
    if (!pressed_keys_.insert(name).second) {
        // Auto-repeat is not a second physical press.
        return events;
    }

    if (profile_.shooting_mode.enabled) {
        const auto& mode = profile_.shooting_mode;
        if (shooting_active_ && !mode.release_key.empty() && name == mode.release_key) {
            stop_shooting(now_ms, events);
        }
        if (!shooting_active_ && !mode.activation_key.empty() && name == mode.activation_key) {
            start_shooting(now_ms, events);
        }
    }

    const auto found = bindings_.find(name);
    if (found != bindings_.end()) {
        for (const auto& ref : found->second) {
            press_binding(ref, now_ms, events);
        }
    }
    return events;
}

std::vector<TouchEvent> TouchMapper::key_up(std::string_view key, std::uint64_t now_ms) {
    std::vector<TouchEvent> events;
    if (key.empty() || pressed_keys_.erase(std::string(key)) == 0) {
        return events;
    }

    if (profile_.shooting_mode.enabled && shooting_active_ &&
        !profile_.shooting_mode.activation_key.empty() &&
        key == profile_.shooting_mode.activation_key) {
        stop_shooting(now_ms, events);
    }

    const auto found = bindings_.find(std::string(key));
    if (found != bindings_.end()) {
        for (const auto& ref : found->second) {
            release_binding(ref, now_ms, events);
        }
    }
    return events;
}

std::vector<TouchEvent> TouchMapper::mouse_move(double dx, double dy,
                                                std::uint64_t now_ms) {
    std::vector<TouchEvent> events;

    if (shooting_active_) {
        const auto found = pointers_.find(shooting_pointer_);
        if (found != pointers_.end()) {
            const auto& mode = profile_.shooting_mode;
            auto& pointer = found->second;
            pointer.norm_x =
                clamp_unit(pointer.norm_x +
                           (dx / static_cast<double>(screen_width_)) * mode.sensitivity);
            const double direction = mode.invert_y ? -1.0 : 1.0;
            pointer.norm_y =
                clamp_unit(pointer.norm_y +
                           (dy / static_cast<double>(screen_height_)) * mode.sensitivity *
                               direction);
            emit_move(pointer, now_ms, events);
        }
        return events;
    }

    steer_joystick(now_ms, dx, dy, events);
    return events;
}

std::vector<TouchEvent> TouchMapper::tick(std::uint64_t now_ms) {
    std::vector<TouchEvent> events;

    for (auto swipe = swipes_.begin(); swipe != swipes_.end();) {
        const auto found = pointers_.find(swipe->pointer);
        if (found == pointers_.end()) {
            swipe = swipes_.erase(swipe);
            continue;
        }

        if (!swipe->moved && now_ms >= swipe->move_at_ms) {
            found->second.norm_x = swipe->end_x;
            found->second.norm_y = swipe->end_y;
            emit_move(found->second, now_ms, events);
            swipe->moved = true;
        }

        if (now_ms >= swipe->up_at_ms) {
            emit_up(found->second, now_ms, events);
            pointers_.erase(found);
            swipe = swipes_.erase(swipe);
            continue;
        }
        ++swipe;
    }

    for (auto& entry : pointers_) {
        auto& pointer = entry.second;
        if (pointer.type != ControlType::RepeatedTap) {
            continue;
        }
        const auto interval =
            repeat_interval_ms(profile_.controls[pointer.control]);
        int pulses = 0;
        while (now_ms >= pointer.next_repeat_ms &&
               pulses < policy_.max_repeat_pulses_per_tick) {
            events.push_back(make_event(TouchPhase::Up, pointer, now_ms));
            events.push_back(make_event(TouchPhase::Down, pointer, now_ms));
            pointer.next_repeat_ms += interval;
            ++pulses;
        }
        if (pulses == policy_.max_repeat_pulses_per_tick &&
            now_ms >= pointer.next_repeat_ms) {
            // A long stall must not produce an unbounded burst later.
            pointer.next_repeat_ms = now_ms + interval;
        }
    }

    return events;
}

std::vector<TouchEvent> TouchMapper::release_all(std::uint64_t now_ms) {
    std::vector<TouchEvent> events;
    for (auto& entry : pointers_) {
        emit_up(entry.second, now_ms, events);
    }

    pointers_.clear();
    pointer_by_control_.clear();
    dpad_.clear();
    joystick_.clear();
    swipes_.clear();
    pressed_keys_.clear();
    active_joystick_.reset();
    shooting_active_ = false;
    shooting_pointer_ = -1;
    return events;
}

bool TouchMapper::shooting_mode_active() const { return shooting_active_; }

std::size_t TouchMapper::active_pointer_count() const { return pointers_.size(); }

bool TouchMapper::is_control_active(std::string_view control_id) const {
    for (const auto& entry : pointers_) {
        if (entry.second.control_id == control_id) {
            return true;
        }
    }
    return false;
}

const KeymapProfile& TouchMapper::profile() const { return profile_; }

void TouchMapper::press_binding(const BindingRef& ref, std::uint64_t now_ms,
                                std::vector<TouchEvent>& events) {
    if (ref.control >= profile_.controls.size()) {
        return;
    }
    const auto& control = profile_.controls[ref.control];

    switch (control.type) {
    case ControlType::Tap:
    case ControlType::Fire:
    case ControlType::Aim: {
        if (pointer_by_control_.find(ref.control) != pointer_by_control_.end()) {
            return;
        }
        attach_absolute(ref.control, control.position.x, control.position.y, now_ms, events);
        return;
    }
    case ControlType::RepeatedTap: {
        if (pointer_by_control_.find(ref.control) != pointer_by_control_.end()) {
            return;
        }
        attach_absolute(ref.control, control.position.x, control.position.y, now_ms, events);
        const auto created = pointer_by_control_.find(ref.control);
        if (created != pointer_by_control_.end()) {
            pointers_[created->second].next_repeat_ms = now_ms + repeat_interval_ms(control);
        }
        return;
    }
    case ControlType::Dpad: {
        auto& state = dpad_[ref.control];
        if (ref.role == "up") {
            state.up = true;
        } else if (ref.role == "down") {
            state.down = true;
        } else if (ref.role == "left") {
            state.left = true;
        } else if (ref.role == "right") {
            state.right = true;
        } else {
            return;
        }
        update_dpad(ref.control, now_ms, events);
        return;
    }
    case ControlType::Joystick: {
        if (ref.role != "primary" ||
            pointer_by_control_.find(ref.control) != pointer_by_control_.end()) {
            return;
        }
        attach_analog(ref.control, now_ms, events);
        if (pointer_by_control_.find(ref.control) != pointer_by_control_.end()) {
            joystick_[ref.control] = AxisState{};
            active_joystick_ = ref.control;
        }
        return;
    }
    case ControlType::Swipe:
        start_swipe(ref.control, ref.role, now_ms, events);
        return;
    case ControlType::Zoom:
    case ControlType::Tilt:
    case ControlType::Combo:
    case ControlType::Macro:
    case ControlType::Custom:
        return;
    }
}

void TouchMapper::release_binding(const BindingRef& ref, std::uint64_t now_ms,
                                  std::vector<TouchEvent>& events) {
    if (ref.control >= profile_.controls.size()) {
        return;
    }
    const auto& control = profile_.controls[ref.control];

    switch (control.type) {
    case ControlType::Tap:
    case ControlType::Fire:
    case ControlType::Aim:
    case ControlType::RepeatedTap:
        lift_control(ref.control, now_ms, events);
        return;
    case ControlType::Dpad: {
        const auto found = dpad_.find(ref.control);
        if (found == dpad_.end()) {
            return;
        }
        auto& state = found->second;
        if (ref.role == "up") {
            state.up = false;
        } else if (ref.role == "down") {
            state.down = false;
        } else if (ref.role == "left") {
            state.left = false;
        } else if (ref.role == "right") {
            state.right = false;
        } else {
            return;
        }
        update_dpad(ref.control, now_ms, events);
        return;
    }
    case ControlType::Joystick:
        if (ref.role == "primary") {
            lift_control(ref.control, now_ms, events);
        }
        return;
    case ControlType::Swipe:
    case ControlType::Zoom:
    case ControlType::Tilt:
    case ControlType::Combo:
    case ControlType::Macro:
    case ControlType::Custom:
        return;
    }
}

int TouchMapper::allocate_pointer() {
    for (int id = 0; id < policy_.max_pointers; ++id) {
        if (pointers_.find(id) == pointers_.end()) {
            return id;
        }
    }
    return -1;
}

std::optional<std::size_t> TouchMapper::aim_control() const {
    for (std::size_t index = 0; index < profile_.controls.size(); ++index) {
        if (profile_.controls[index].type == ControlType::Aim) {
            return index;
        }
    }
    return std::nullopt;
}

void TouchMapper::attach_absolute(std::size_t control, double norm_x, double norm_y,
                                  std::uint64_t now_ms,
                                  std::vector<TouchEvent>& events) {
    if (pointer_by_control_.find(control) != pointer_by_control_.end()) {
        return;
    }
    const int id = allocate_pointer();
    if (id < 0) {
        return;
    }

    const auto& definition = profile_.controls[control];
    ActivePointer pointer;
    pointer.id = id;
    pointer.control = control;
    pointer.type = definition.type;
    pointer.control_id = definition.id;
    pointer.norm_x = clamp_unit(norm_x);
    pointer.norm_y = clamp_unit(norm_y);

    const auto inserted = pointers_.emplace(id, std::move(pointer));
    pointer_by_control_[control] = id;
    emit_down(inserted.first->second, now_ms, events);
}

void TouchMapper::attach_analog(std::size_t control, std::uint64_t now_ms,
                                std::vector<TouchEvent>& events) {
    if (pointer_by_control_.find(control) != pointer_by_control_.end()) {
        return;
    }
    const int id = allocate_pointer();
    if (id < 0) {
        return;
    }

    const auto& definition = profile_.controls[control];
    ActivePointer pointer;
    pointer.id = id;
    pointer.control = control;
    pointer.type = definition.type;
    pointer.control_id = definition.id;
    apply_position(pointer);

    const auto inserted = pointers_.emplace(id, std::move(pointer));
    pointer_by_control_[control] = id;
    emit_down(inserted.first->second, now_ms, events);
}

void TouchMapper::lift_control(std::size_t control, std::uint64_t now_ms,
                               std::vector<TouchEvent>& events) {
    const auto by_control = pointer_by_control_.find(control);
    if (by_control == pointer_by_control_.end()) {
        return;
    }

    const auto found = pointers_.find(by_control->second);
    if (found != pointers_.end()) {
        emit_up(found->second, now_ms, events);
        pointers_.erase(found);
    }
    pointer_by_control_.erase(by_control);

    if (active_joystick_ == control) {
        active_joystick_.reset();
        joystick_.erase(control);
    }
}

void TouchMapper::update_dpad(std::size_t control, std::uint64_t now_ms,
                              std::vector<TouchEvent>& events) {
    const auto& state = dpad_[control];
    const int dx = (state.right ? 1 : 0) - (state.left ? 1 : 0);
    const int dy = (state.down ? 1 : 0) - (state.up ? 1 : 0);

    if (dx == 0 && dy == 0) {
        lift_control(control, now_ms, events);
        return;
    }

    double unit_x = static_cast<double>(dx);
    double unit_y = static_cast<double>(dy);
    const double length = std::sqrt(unit_x * unit_x + unit_y * unit_y);
    if (length > 0.0) {
        unit_x /= length;
        unit_y /= length;
    }

    const auto& definition = profile_.controls[control];
    const double offset_x = unit_x * definition.size.x / 2.0;
    const double offset_y = unit_y * definition.size.y / 2.0;

    const auto existing = pointer_by_control_.find(control);
    if (existing == pointer_by_control_.end()) {
        const int id = allocate_pointer();
        if (id < 0) {
            return;
        }
        ActivePointer pointer;
        pointer.id = id;
        pointer.control = control;
        pointer.type = ControlType::Dpad;
        pointer.control_id = definition.id;
        pointer.offset_x = offset_x;
        pointer.offset_y = offset_y;
        apply_position(pointer);
        const auto inserted = pointers_.emplace(id, std::move(pointer));
        pointer_by_control_[control] = id;
        emit_down(inserted.first->second, now_ms, events);
        return;
    }

    auto& pointer = pointers_[existing->second];
    pointer.offset_x = offset_x;
    pointer.offset_y = offset_y;
    apply_position(pointer);
    emit_move(pointer, now_ms, events);
}

void TouchMapper::steer_joystick(std::uint64_t now_ms, double dx, double dy,
                                 std::vector<TouchEvent>& events) {
    if (!active_joystick_.has_value()) {
        return;
    }
    const auto existing = pointer_by_control_.find(*active_joystick_);
    if (existing == pointer_by_control_.end()) {
        return;
    }

    const auto& definition = profile_.controls[*active_joystick_];
    const double sensitivity = definition.sensitivity > 0.0 ? definition.sensitivity : 1.0;
    auto& axis = joystick_[*active_joystick_];
    axis.x += (dx / static_cast<double>(screen_width_)) * sensitivity;
    axis.y += (dy / static_cast<double>(screen_height_)) * sensitivity;

    double length = std::sqrt(axis.x * axis.x + axis.y * axis.y);
    if (length > 1.0) {
        axis.x /= length;
        axis.y /= length;
        length = 1.0;
    }

    double magnitude = 0.0;
    if (length > definition.dead_zone) {
        const double span = std::max(1e-9, 1.0 - definition.dead_zone);
        magnitude = (length - definition.dead_zone) / span;
    }

    double unit_x = 0.0;
    double unit_y = 0.0;
    if (length > 1e-9) {
        unit_x = axis.x / length;
        unit_y = axis.y / length;
    }

    auto& pointer = pointers_[existing->second];
    pointer.offset_x = unit_x * (definition.size.x / 2.0) * magnitude;
    pointer.offset_y = unit_y * (definition.size.y / 2.0) * magnitude;
    apply_position(pointer);
    emit_move(pointer, now_ms, events);
}

void TouchMapper::start_swipe(std::size_t control, const std::string& role,
                              std::uint64_t now_ms, std::vector<TouchEvent>& events) {
    double direction_x = 0.0;
    double direction_y = 0.0;
    if (role == "left") {
        direction_x = -1.0;
    } else if (role == "right") {
        direction_x = 1.0;
    } else if (role == "down") {
        direction_y = 1.0;
    } else if (role == "up" || role == "primary") {
        direction_y = -1.0;
    } else {
        return;
    }

    const auto& definition = profile_.controls[control];
    const double distance_x = definition.size.x * policy_.swipe_distance_scale;
    const double distance_y = definition.size.y * policy_.swipe_distance_scale;
    const double start_x =
        clamp_unit(definition.position.x - direction_x * distance_x / 2.0);
    const double start_y =
        clamp_unit(definition.position.y - direction_y * distance_y / 2.0);
    const double end_x =
        clamp_unit(definition.position.x + direction_x * distance_x / 2.0);
    const double end_y =
        clamp_unit(definition.position.y + direction_y * distance_y / 2.0);

    const int id = allocate_pointer();
    if (id < 0) {
        return;
    }

    ActivePointer pointer;
    pointer.id = id;
    pointer.control = control;
    pointer.type = ControlType::Swipe;
    pointer.control_id = definition.id;
    pointer.norm_x = start_x;
    pointer.norm_y = start_y;

    const auto inserted = pointers_.emplace(id, std::move(pointer));
    emit_down(inserted.first->second, now_ms, events);

    swipes_.push_back(PendingSwipe{
        id, end_x, end_y, now_ms + policy_.swipe_duration_ms,
        now_ms + policy_.swipe_duration_ms + policy_.swipe_release_delay_ms, false});
}

void TouchMapper::start_shooting(std::uint64_t now_ms, std::vector<TouchEvent>& events) {
    if (shooting_active_) {
        return;
    }
    const int id = allocate_pointer();
    if (id < 0) {
        return;
    }

    ActivePointer pointer;
    pointer.id = id;
    pointer.type = ControlType::Aim;
    pointer.control_id = "shooting";

    const auto aim = aim_control();
    if (aim.has_value()) {
        const auto& definition = profile_.controls[*aim];
        pointer.control = *aim;
        pointer.control_id = definition.id;
        pointer.norm_x = definition.position.x;
        pointer.norm_y = definition.position.y;
    } else {
        pointer.control = profile_.controls.size();
        pointer.norm_x = 0.5;
        pointer.norm_y = 0.5;
    }

    const auto inserted = pointers_.emplace(id, std::move(pointer));
    shooting_active_ = true;
    shooting_pointer_ = id;
    emit_down(inserted.first->second, now_ms, events);
}

void TouchMapper::stop_shooting(std::uint64_t now_ms, std::vector<TouchEvent>& events) {
    if (!shooting_active_) {
        return;
    }
    const auto found = pointers_.find(shooting_pointer_);
    if (found != pointers_.end()) {
        emit_up(found->second, now_ms, events);
        pointers_.erase(found);
    }
    shooting_active_ = false;
    shooting_pointer_ = -1;
}

void TouchMapper::emit_down(ActivePointer& pointer, std::uint64_t now_ms,
                            std::vector<TouchEvent>& events) {
    auto event = make_event(TouchPhase::Down, pointer, now_ms);
    pointer.last_x = event.x;
    pointer.last_y = event.y;
    events.push_back(std::move(event));
}

void TouchMapper::emit_move(ActivePointer& pointer, std::uint64_t now_ms,
                            std::vector<TouchEvent>& events) {
    auto event = make_event(TouchPhase::Move, pointer, now_ms);
    if (event.x == pointer.last_x && event.y == pointer.last_y) {
        return;
    }
    pointer.last_x = event.x;
    pointer.last_y = event.y;
    events.push_back(std::move(event));
}

void TouchMapper::emit_up(ActivePointer& pointer, std::uint64_t now_ms,
                          std::vector<TouchEvent>& events) {
    events.push_back(make_event(TouchPhase::Up, pointer, now_ms));
}

TouchEvent TouchMapper::make_event(TouchPhase phase, const ActivePointer& pointer,
                                   std::uint64_t now_ms) const {
    const auto [x, y] = pixel_position(pointer);
    return TouchEvent{phase, pointer.id, x, y, now_ms, pointer.control_id};
}

std::pair<int, int> TouchMapper::pixel_position(const ActivePointer& pointer) const {
    return {pixel_for(pointer.norm_x, screen_width_),
            pixel_for(pointer.norm_y, screen_height_)};
}

void TouchMapper::apply_position(ActivePointer& pointer) const {
    const auto& definition = profile_.controls[pointer.control];
    pointer.norm_x = clamp_unit(definition.position.x + pointer.offset_x);
    pointer.norm_y = clamp_unit(definition.position.y + pointer.offset_y);
}

} // namespace veldroid::gaming
