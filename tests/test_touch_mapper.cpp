#include "veldroid/gaming/touch_mapper.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using veldroid::gaming::Control;
using veldroid::gaming::ControlType;
using veldroid::gaming::KeymapProfile;
using veldroid::gaming::TouchEvent;
using veldroid::gaming::TouchMapper;
using veldroid::gaming::TouchMapperPolicy;
using veldroid::gaming::TouchPhase;

namespace {

KeymapProfile make_profile() {
    KeymapProfile profile;
    profile.game_id = "test";
    profile.shooting_mode.enabled = true;
    profile.shooting_mode.activation_key = "F1";
    profile.shooting_mode.release_key = "ESC";
    profile.shooting_mode.sensitivity = 0.5;
    profile.shooting_mode.invert_y = false;

    Control jump;
    jump.id = "jump";
    jump.type = ControlType::Tap;
    jump.position = {0.5, 0.8};
    jump.size = {0.1, 0.1};
    jump.bindings = {{"primary", "SPACE"}};
    profile.controls.push_back(jump);

    Control move;
    move.id = "move";
    move.type = ControlType::Dpad;
    move.position = {0.2, 0.8};
    move.size = {0.2, 0.2};
    move.bindings = {{"up", "W"}, {"down", "S"}, {"left", "A"}, {"right", "D"}};
    profile.controls.push_back(move);

    Control stick;
    stick.id = "stick";
    stick.type = ControlType::Joystick;
    stick.position = {0.8, 0.8};
    stick.size = {0.2, 0.2};
    stick.bindings = {{"primary", "J"}};
    stick.sensitivity = 1.0;
    stick.dead_zone = 0.1;
    profile.controls.push_back(stick);

    Control fire;
    fire.id = "fire";
    fire.type = ControlType::RepeatedTap;
    fire.position = {0.9, 0.5};
    fire.size = {0.08, 0.08};
    fire.bindings = {{"primary", "F"}};
    fire.repeat_interval_ms = 100.0;
    profile.controls.push_back(fire);

    Control swipe;
    swipe.id = "swipe";
    swipe.type = ControlType::Swipe;
    swipe.position = {0.5, 0.5};
    swipe.size = {0.2, 0.2};
    swipe.bindings = {{"up", "UP"}};
    profile.controls.push_back(swipe);

    Control aim;
    aim.id = "aim";
    aim.type = ControlType::Aim;
    aim.position = {0.7, 0.4};
    aim.size = {0.08, 0.08};
    aim.bindings = {{"primary", "MOUSE_RIGHT"}};
    profile.controls.push_back(aim);

    return profile;
}

} // namespace

TEST(TouchMapper, TapPressAndReleaseProducesDownThenUpAtScaledPixels) {
    TouchMapper mapper(make_profile(), 1000, 500);

    const auto down = mapper.key_down("SPACE", 100);
    ASSERT_EQ(down.size(), 1U);
    EXPECT_EQ(down[0].phase, TouchPhase::Down);
    EXPECT_EQ(down[0].pointer_id, 0);
    EXPECT_EQ(down[0].control_id, "jump");
    EXPECT_EQ(down[0].x, 500);
    EXPECT_EQ(down[0].y, 399);
    EXPECT_EQ(down[0].timestamp_ms, 100U);

    EXPECT_TRUE(mapper.is_control_active("jump"));
    EXPECT_EQ(mapper.active_pointer_count(), 1U);

    const auto up = mapper.key_up("SPACE", 200);
    ASSERT_EQ(up.size(), 1U);
    EXPECT_EQ(up[0].phase, TouchPhase::Up);
    EXPECT_EQ(up[0].pointer_id, 0);
    EXPECT_EQ(up[0].x, 500);
    EXPECT_EQ(up[0].y, 399);
    EXPECT_FALSE(mapper.is_control_active("jump"));
    EXPECT_EQ(mapper.active_pointer_count(), 0U);
}

TEST(TouchMapper, AutoRepeatAndUnknownKeysDoNotCreateTouches) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("SPACE", 0).size(), 1U);
    EXPECT_TRUE(mapper.key_down("SPACE", 10).empty());
    EXPECT_TRUE(mapper.key_down("NOT_BOUND", 20).empty());
    EXPECT_EQ(mapper.active_pointer_count(), 1U);

    EXPECT_TRUE(mapper.key_up("NOT_BOUND", 30).empty());
}

TEST(TouchMapper, DpadCombinesDirectionsAndReusesOnePointer) {
    TouchMapper mapper(make_profile(), 1000, 1000);

    const auto up = mapper.key_down("W", 0);
    ASSERT_EQ(up.size(), 1U);
    EXPECT_EQ(up[0].phase, TouchPhase::Down);
    EXPECT_EQ(up[0].pointer_id, 0);
    EXPECT_EQ(up[0].x, 200);
    EXPECT_EQ(up[0].y, 699);

    const auto diagonal = mapper.key_down("D", 10);
    ASSERT_EQ(diagonal.size(), 1U);
    EXPECT_EQ(diagonal[0].phase, TouchPhase::Move);
    EXPECT_EQ(diagonal[0].pointer_id, 0);
    EXPECT_NEAR(diagonal[0].x - 200, -(diagonal[0].y - 799), 1.0);
    EXPECT_NEAR(diagonal[0].x, 270, 1);
    EXPECT_NEAR(diagonal[0].y, 729, 1);

    const auto right = mapper.key_up("W", 20);
    ASSERT_EQ(right.size(), 1U);
    EXPECT_EQ(right[0].phase, TouchPhase::Move);
    EXPECT_EQ(right[0].pointer_id, 0);
    EXPECT_EQ(right[0].x, 300);
    EXPECT_EQ(right[0].y, 799);

    const auto lifted = mapper.key_up("D", 30);
    ASSERT_EQ(lifted.size(), 1U);
    EXPECT_EQ(lifted[0].phase, TouchPhase::Up);
    EXPECT_EQ(lifted[0].pointer_id, 0);
    EXPECT_EQ(mapper.active_pointer_count(), 0U);
}

TEST(TouchMapper, MovementAndJumpUseSeparatePointers) {
    TouchMapper mapper(make_profile(), 1000, 1000);

    ASSERT_EQ(mapper.key_down("W", 0).size(), 1U);
    const auto jump = mapper.key_down("SPACE", 10);
    ASSERT_EQ(jump.size(), 1U);
    EXPECT_EQ(jump[0].pointer_id, 1);
    EXPECT_EQ(mapper.active_pointer_count(), 2U);

    const auto movement_up = mapper.key_up("W", 20);
    ASSERT_EQ(movement_up.size(), 1U);
    EXPECT_EQ(movement_up[0].pointer_id, 0);
    EXPECT_EQ(movement_up[0].phase, TouchPhase::Up);
    EXPECT_EQ(mapper.active_pointer_count(), 1U);

    const auto jump_up = mapper.key_up("SPACE", 30);
    ASSERT_EQ(jump_up.size(), 1U);
    EXPECT_EQ(jump_up[0].pointer_id, 1);
    EXPECT_EQ(jump_up[0].phase, TouchPhase::Up);
    EXPECT_EQ(mapper.active_pointer_count(), 0U);
}

TEST(TouchMapper, PointerIdsAreReusedAfterRelease) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("W", 0).size(), 1U);
    ASSERT_EQ(mapper.key_up("W", 10).size(), 1U);
    const auto jump = mapper.key_down("SPACE", 20);
    ASSERT_EQ(jump.size(), 1U);
    EXPECT_EQ(jump[0].pointer_id, 0);
}

TEST(TouchMapper, ResolutionChangeRescalesHeldTouches) {
    TouchMapper mapper(make_profile(), 1000, 1000);

    const auto down = mapper.key_down("SPACE", 0);
    ASSERT_EQ(down.size(), 1U);
    EXPECT_EQ(down[0].x, 500);
    EXPECT_EQ(down[0].y, 799);

    const auto moved = mapper.set_resolution(2000, 1000, 10);
    ASSERT_EQ(moved.size(), 1U);
    EXPECT_EQ(moved[0].phase, TouchPhase::Move);
    EXPECT_EQ(moved[0].pointer_id, 0);
    EXPECT_EQ(moved[0].x, 1000);
    EXPECT_EQ(moved[0].y, 799);
    EXPECT_EQ(mapper.screen_width(), 2000);
    EXPECT_EQ(mapper.screen_height(), 1000);

    EXPECT_TRUE(mapper.set_resolution(2000, 1000, 20).empty());
}

TEST(TouchMapper, RepeatedTapUsesElapsedTimeNotTickCount) {
    TouchMapper burst(make_profile(), 1000, 500);
    TouchMapper steady(make_profile(), 1000, 500);

    ASSERT_EQ(burst.key_down("F", 0).size(), 1U);
    ASSERT_EQ(steady.key_down("F", 0).size(), 1U);

    EXPECT_TRUE(burst.tick(99).empty());

    int burst_pulses = 0;
    for (const auto& event : burst.tick(350)) {
        if (event.phase == TouchPhase::Up) {
            ++burst_pulses;
        }
    }
    EXPECT_EQ(burst_pulses, 3);

    int steady_pulses = 0;
    for (std::uint64_t now = 10; now <= 350; now += 10) {
        for (const auto& event : steady.tick(now)) {
            if (event.phase == TouchPhase::Up) {
                ++steady_pulses;
            }
        }
    }
    EXPECT_EQ(steady_pulses, burst_pulses);

    const auto released = burst.key_up("F", 360);
    ASSERT_EQ(released.size(), 1U);
    EXPECT_EQ(released[0].phase, TouchPhase::Up);
    EXPECT_TRUE(burst.tick(500).empty());
    EXPECT_EQ(burst.active_pointer_count(), 0U);
}

TEST(TouchMapper, JoystickDeadZoneKeepsTheTouchAtTheCentre) {
    TouchMapper mapper(make_profile(), 1000, 500);

    const auto down = mapper.key_down("J", 0);
    ASSERT_EQ(down.size(), 1U);
    EXPECT_EQ(down[0].x, 799);
    EXPECT_EQ(down[0].y, 399);

    // 50 / 1000 = 0.05, inside the 0.1 dead zone.
    EXPECT_TRUE(mapper.mouse_move(50, 0, 10).empty());
    EXPECT_EQ(mapper.active_pointer_count(), 1U);
}

TEST(TouchMapper, JoystickMovesAndClampsToItsRadius) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("J", 0).size(), 1U);

    const auto moved = mapper.mouse_move(500, 0, 10);
    ASSERT_EQ(moved.size(), 1U);
    EXPECT_EQ(moved[0].phase, TouchPhase::Move);
    EXPECT_NEAR(moved[0].x, 844, 1);
    EXPECT_EQ(moved[0].y, 399);

    const auto edge = mapper.mouse_move(10000, 0, 20);
    ASSERT_EQ(edge.size(), 1U);
    EXPECT_NEAR(edge[0].x, 899, 1);
    EXPECT_EQ(edge[0].y, 399);
    EXPECT_TRUE(mapper.mouse_move(10000, 0, 30).empty());

    const auto up = mapper.key_up("J", 40);
    ASSERT_EQ(up.size(), 1U);
    EXPECT_EQ(up[0].phase, TouchPhase::Up);
    EXPECT_TRUE(mapper.mouse_move(1000, 0, 50).empty());
}

TEST(TouchMapper, ShootingModeSteersTheAimPointer) {
    TouchMapper mapper(make_profile(), 1000, 500);

    EXPECT_TRUE(mapper.mouse_move(500, 500, 0).empty());
    EXPECT_FALSE(mapper.shooting_mode_active());

    const auto engaged = mapper.key_down("F1", 10);
    ASSERT_EQ(engaged.size(), 1U);
    EXPECT_EQ(engaged[0].phase, TouchPhase::Down);
    EXPECT_EQ(engaged[0].control_id, "aim");
    EXPECT_EQ(engaged[0].x, 699);
    EXPECT_EQ(engaged[0].y, 200);
    EXPECT_TRUE(mapper.shooting_mode_active());

    const auto moved = mapper.mouse_move(100, 100, 20);
    ASSERT_EQ(moved.size(), 1U);
    EXPECT_EQ(moved[0].phase, TouchPhase::Move);
    EXPECT_EQ(moved[0].x, 749);
    EXPECT_EQ(moved[0].y, 250);

    const auto released = mapper.key_down("ESC", 30);
    ASSERT_EQ(released.size(), 1U);
    EXPECT_EQ(released[0].phase, TouchPhase::Up);
    EXPECT_FALSE(mapper.shooting_mode_active());
    EXPECT_EQ(mapper.active_pointer_count(), 0U);

    EXPECT_TRUE(mapper.key_up("F1", 40).empty());
    const auto reengaged = mapper.key_down("F1", 50);
    ASSERT_EQ(reengaged.size(), 1U);
    EXPECT_EQ(mapper.key_up("F1", 60).size(), 1U);
    EXPECT_FALSE(mapper.shooting_mode_active());
}

TEST(TouchMapper, ShootingModeHonoursInvertedY) {
    auto profile = make_profile();
    profile.shooting_mode.invert_y = true;
    TouchMapper mapper(std::move(profile), 1000, 500);

    ASSERT_EQ(mapper.key_down("F1", 0).size(), 1U);
    const auto moved = mapper.mouse_move(0, 100, 10);
    ASSERT_EQ(moved.size(), 1U);
    EXPECT_EQ(moved[0].x, 699);
    EXPECT_NEAR(moved[0].y, 150, 1);
}

TEST(TouchMapper, ShootingModeTakesPrecedenceOverAnActiveJoystick) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("J", 0).size(), 1U);
    ASSERT_EQ(mapper.key_down("F1", 10).size(), 1U);

    const auto moved = mapper.mouse_move(100, 0, 20);
    ASSERT_EQ(moved.size(), 1U);
    EXPECT_EQ(moved[0].control_id, "aim");
}

TEST(TouchMapper, SwipeScriptsDownMoveAndUp) {
    TouchMapper mapper(make_profile(), 1000, 500);

    const auto down = mapper.key_down("UP", 0);
    ASSERT_EQ(down.size(), 1U);
    EXPECT_EQ(down[0].phase, TouchPhase::Down);
    EXPECT_EQ(down[0].x, 500);
    EXPECT_EQ(down[0].y, 299);

    EXPECT_TRUE(mapper.tick(179).empty());

    const auto moved = mapper.tick(180);
    ASSERT_EQ(moved.size(), 1U);
    EXPECT_EQ(moved[0].phase, TouchPhase::Move);
    EXPECT_EQ(moved[0].x, 500);
    EXPECT_EQ(moved[0].y, 200);

    const auto up = mapper.tick(196);
    ASSERT_EQ(up.size(), 1U);
    EXPECT_EQ(up[0].phase, TouchPhase::Up);
    EXPECT_EQ(up[0].x, 500);
    EXPECT_EQ(up[0].y, 200);
    EXPECT_EQ(mapper.active_pointer_count(), 0U);
}

TEST(TouchMapper, SwipeCompletesInOneLateTick) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("UP", 0).size(), 1U);
    const auto events = mapper.tick(500);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events[0].phase, TouchPhase::Move);
    EXPECT_EQ(events[1].phase, TouchPhase::Up);
    EXPECT_EQ(mapper.active_pointer_count(), 0U);
}

TEST(TouchMapper, ReleasingTheSwipeKeyDoesNotCancelTheGesture) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("UP", 0).size(), 1U);
    EXPECT_TRUE(mapper.key_up("UP", 10).empty());
    EXPECT_EQ(mapper.tick(180).size(), 1U);
    EXPECT_EQ(mapper.tick(196).size(), 1U);
}

TEST(TouchMapper, ReleaseAllLiftsEveryPointerAndClearsModes) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("W", 0).size(), 1U);
    ASSERT_EQ(mapper.key_down("SPACE", 10).size(), 1U);
    ASSERT_EQ(mapper.key_down("F1", 20).size(), 1U);
    ASSERT_EQ(mapper.active_pointer_count(), 3U);

    const auto released = mapper.release_all(30);
    ASSERT_EQ(released.size(), 3U);
    for (const auto& event : released) {
        EXPECT_EQ(event.phase, TouchPhase::Up);
    }
    EXPECT_EQ(mapper.active_pointer_count(), 0U);
    EXPECT_FALSE(mapper.shooting_mode_active());
    EXPECT_TRUE(mapper.key_up("W", 40).empty());
    EXPECT_TRUE(mapper.tick(500).empty());
}

TEST(TouchMapper, PointerCapDropsExtraPressesInsteadOfQueueingThem) {
    TouchMapperPolicy policy;
    policy.max_pointers = 1;
    TouchMapper mapper(make_profile(), 1000, 500, policy);

    ASSERT_EQ(mapper.key_down("W", 0).size(), 1U);
    EXPECT_TRUE(mapper.key_down("SPACE", 10).empty());
    EXPECT_EQ(mapper.active_pointer_count(), 1U);
    EXPECT_FALSE(mapper.is_control_active("jump"));

    ASSERT_EQ(mapper.key_up("W", 20).size(), 1U);
    EXPECT_TRUE(mapper.key_up("SPACE", 25).empty());
    const auto jump = mapper.key_down("SPACE", 30);
    ASSERT_EQ(jump.size(), 1U);
    EXPECT_EQ(jump[0].pointer_id, 0);
}

TEST(TouchMapper, UnsupportedControlTypesAreIgnored) {
    auto profile = make_profile();
    Control custom;
    custom.id = "custom";
    custom.type = ControlType::Custom;
    custom.position = {0.5, 0.5};
    custom.bindings = {{"primary", "X"}};
    profile.controls.push_back(custom);

    TouchMapper mapper(std::move(profile), 1000, 500);
    EXPECT_TRUE(mapper.key_down("X", 0).empty());
    EXPECT_EQ(mapper.active_pointer_count(), 0U);
}

TEST(TouchMapper, NonPositiveResolutionIsClampedToOnePixel) {
    TouchMapper mapper(make_profile(), 0, -5);
    EXPECT_EQ(mapper.screen_width(), 1);
    EXPECT_EQ(mapper.screen_height(), 1);

    const auto down = mapper.key_down("SPACE", 0);
    ASSERT_EQ(down.size(), 1U);
    EXPECT_EQ(down[0].x, 0);
    EXPECT_EQ(down[0].y, 0);
}

TEST(TouchMapper, ReleasedKeysDoNotEmitTwice) {
    TouchMapper mapper(make_profile(), 1000, 500);

    ASSERT_EQ(mapper.key_down("W", 0).size(), 1U);
    ASSERT_EQ(mapper.key_up("W", 10).size(), 1U);
    EXPECT_TRUE(mapper.key_up("W", 20).empty());
}
