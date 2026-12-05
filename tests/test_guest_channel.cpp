#include "veldroid/protocol/guest_channel.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace protocol = veldroid::protocol;

namespace {

using veldroid::core::ValidationReport;
using protocol::BootStage;
using protocol::BootStatus;
using protocol::GuestChannel;
using protocol::GuestRecoveryKind;
using protocol::GuestSessionPolicy;
using protocol::GuestSessionState;
using protocol::MessageType;

bool has_code(const ValidationReport& report, std::string_view code) {
    for (const auto& issue : report.issues()) {
        if (issue.code == std::string(code)) {
            return true;
        }
    }
    return false;
}

GuestSessionPolicy fast_policy() {
    GuestSessionPolicy policy;
    policy.hello_timeout_ms = 1'000;
    policy.ready_timeout_ms = 5'000;
    policy.shutdown_timeout_ms = 2'000;
    return policy;
}

std::string raw_frame(std::string_view body) {
    const auto length = static_cast<std::uint32_t>(body.size());
    std::string frame(protocol::kFrameHeaderBytes, '\0');
    frame[0] = static_cast<char>((length >> 24U) & 0xFFU);
    frame[1] = static_cast<char>((length >> 16U) & 0xFFU);
    frame[2] = static_cast<char>((length >> 8U) & 0xFFU);
    frame[3] = static_cast<char>(length & 0xFFU);
    frame.append(body.data(), body.size());
    return frame;
}

std::string length_header(std::uint32_t length) {
    std::string header(protocol::kFrameHeaderBytes, '\0');
    header[0] = static_cast<char>((length >> 24U) & 0xFFU);
    header[1] = static_cast<char>((length >> 16U) & 0xFFU);
    header[2] = static_cast<char>((length >> 8U) & 0xFFU);
    header[3] = static_cast<char>(length & 0xFFU);
    return header;
}

std::string frame_for(const protocol::Envelope& envelope) {
    const auto frame = protocol::encode_frame(envelope);
    EXPECT_TRUE(frame.has_value());
    return frame.value_or(std::string{});
}

std::string hello_frame(std::uint64_t sequence = 1) {
    protocol::Hello hello;
    hello.image_version = "aosp_x86_64-15.0.0_r1";
    hello.android_api_level = 35;
    hello.capabilities = {"input", "health"};
    return frame_for(protocol::make_message(MessageType::Hello, sequence,
                                            protocol::make_hello(hello)));
}

std::string boot_frame(BootStage stage, std::uint64_t sequence,
                       std::string detail = {}) {
    BootStatus status;
    status.stage = stage;
    status.detail = std::move(detail);
    return frame_for(protocol::make_message(MessageType::BootState, sequence,
                                            protocol::make_boot_state(status)));
}

std::string health_frame(std::uint64_t uptime, std::uint64_t sequence) {
    protocol::Health health;
    health.uptime_seconds = uptime;
    return frame_for(protocol::make_message(MessageType::Health, sequence,
                                            protocol::make_health(health)));
}

} // namespace

TEST(GuestChannel, OpenClearsAPartialFrameFromThePreviousChannel) {
    GuestChannel channel(fast_policy());
    channel.open(0);

    const auto hello = hello_frame();
    ASSERT_TRUE(channel.receive(std::string_view(hello).substr(0, 2), 10).ok());
    EXPECT_EQ(channel.buffered_bytes(), 2U);
    EXPECT_EQ(channel.session().state(), GuestSessionState::AwaitingHello);

    channel.open(20);
    EXPECT_EQ(channel.buffered_bytes(), 0U);
    EXPECT_EQ(channel.session().state(), GuestSessionState::AwaitingHello);

    EXPECT_TRUE(channel.receive(hello, 30).ok());
    EXPECT_EQ(channel.session().state(), GuestSessionState::Booting);
}

TEST(GuestChannel, SplitFrameIsAppliedOnlyWhenComplete) {
    GuestChannel channel(fast_policy());
    channel.open(0);

    const auto hello = hello_frame();
    const auto half = hello.size() / 2;
    EXPECT_TRUE(channel.receive(std::string_view(hello).substr(0, half), 10).ok());
    EXPECT_EQ(channel.session().state(), GuestSessionState::AwaitingHello);
    EXPECT_GT(channel.buffered_bytes(), 0U);

    EXPECT_TRUE(channel.receive(std::string_view(hello).substr(half), 20).ok());
    EXPECT_EQ(channel.session().state(), GuestSessionState::Booting);
    EXPECT_EQ(channel.buffered_bytes(), 0U);
}

TEST(GuestChannel, CoalescedFramesAreAppliedInArrivalOrder) {
    GuestChannel channel(fast_policy());
    channel.open(0);

    const auto report = channel.receive(
        hello_frame(1) + boot_frame(BootStage::Ready, 2), 100);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(channel.session().state(), GuestSessionState::Ready);
    EXPECT_EQ(channel.session().snapshot().last_guest_sequence, 2U);
    ASSERT_TRUE(channel.session().snapshot().hello.has_value());
}

TEST(GuestChannel, HealthIsStoredAfterReady) {
    GuestChannel channel(fast_policy());
    channel.open(0);

    const auto report = channel.receive(
        hello_frame(1) + boot_frame(BootStage::Ready, 2) + health_frame(42, 3), 100);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(channel.session().state(), GuestSessionState::Ready);
    ASSERT_TRUE(channel.session().snapshot().health.has_value());
    EXPECT_EQ(channel.session().snapshot().health->uptime_seconds, 42U);
}

TEST(GuestChannel, MalformedJsonIsReportedAndTheNextFrameStillApplies) {
    GuestChannel channel(fast_policy());
    channel.open(0);
    ASSERT_TRUE(channel.receive(hello_frame(), 10).ok());

    const auto report =
        channel.receive(raw_frame("{not json") + boot_frame(BootStage::Ready, 2), 20);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.frame.json"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::Ready);
}

TEST(GuestChannel, SemanticallyInvalidFrameIsSkippedWithoutFaulting) {
    GuestChannel channel(fast_policy());
    channel.open(0);
    ASSERT_TRUE(channel.receive(hello_frame(), 10).ok());

    const std::string wrong_version =
        R"({"protocol_version":2,"type":"boot_state","sequence":2,"payload":{"stage":"ready"}})";
    const auto bad = channel.receive(raw_frame(wrong_version), 20);
    EXPECT_FALSE(bad.ok());
    EXPECT_TRUE(has_code(bad, "protocol.version"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::Booting);

    EXPECT_TRUE(channel.receive(boot_frame(BootStage::Ready, 3), 30).ok());
    EXPECT_EQ(channel.session().state(), GuestSessionState::Ready);
}

TEST(GuestChannel, ZeroLengthFrameResetsTheStreamAndFailsTheConnection) {
    GuestChannel channel(fast_policy());
    channel.open(0);

    const auto report = channel.receive(std::string(4, '\0'), 10);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.frame.empty"));
    EXPECT_TRUE(has_code(report, "session.connection_failed"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::ConnectionFailed);
    EXPECT_TRUE(channel.session().terminal());
    EXPECT_EQ(channel.buffered_bytes(), 0U);
    EXPECT_EQ(channel.session().snapshot().recovery, GuestRecoveryKind::Reconnect);
}

TEST(GuestChannel, OversizedFrameResetsTheStreamAndFailsTheConnection) {
    GuestChannel channel(fast_policy());
    channel.open(0);

    const auto length = static_cast<std::uint32_t>(protocol::kMaxFrameBytes + 1U);
    const auto report = channel.receive(length_header(length), 10);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.frame.too_large"));
    EXPECT_TRUE(has_code(report, "session.connection_failed"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::ConnectionFailed);
    EXPECT_EQ(channel.buffered_bytes(), 0U);
}

TEST(GuestChannel, BytesBeforeOpenAreDropped) {
    GuestChannel channel(fast_policy());
    const auto report = channel.receive(hello_frame(), 0);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "channel.not_open"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::Idle);
    EXPECT_EQ(channel.buffered_bytes(), 0U);
}

TEST(GuestChannel, BytesAfterTerminalAreDropped) {
    GuestChannel channel(fast_policy());
    channel.open(0);
    channel.fail_connection(10, "connect refused");
    ASSERT_TRUE(channel.session().terminal());

    const auto report = channel.receive(hello_frame(), 20);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "channel.terminal"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::ConnectionFailed);
    EXPECT_EQ(channel.buffered_bytes(), 0U);
}

TEST(GuestChannel, ConnectionFailureIsDiagnosableAndDropsPartialBytes) {
    GuestChannel channel(fast_policy());
    channel.open(0);
    const auto hello = hello_frame();
    channel.receive(std::string_view(hello).substr(0, 3), 5);
    ASSERT_GT(channel.buffered_bytes(), 0U);

    const auto report = channel.fail_connection(10, "named pipe open failed");
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "session.connection_failed"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::ConnectionFailed);
    EXPECT_EQ(channel.buffered_bytes(), 0U);

    const auto recovery = protocol::recovery_for(channel.session().snapshot());
    EXPECT_EQ(recovery.kind, GuestRecoveryKind::Reconnect);
    EXPECT_NE(recovery.detail.find("named pipe open failed"), std::string::npos);
}

TEST(GuestChannel, TickDrivesTheSessionDeadline) {
    GuestChannel channel(fast_policy());
    channel.open(0);

    EXPECT_TRUE(channel.tick(999).ok());
    EXPECT_EQ(channel.session().state(), GuestSessionState::AwaitingHello);

    const auto report = channel.tick(1'000);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "session.timeout"));
    EXPECT_EQ(channel.session().state(), GuestSessionState::Hung);
    EXPECT_EQ(channel.session().snapshot().recovery, GuestRecoveryKind::Reconnect);
}

TEST(GuestChannel, CloseAndResetClearTheChannel) {
    GuestChannel channel(fast_policy());
    channel.open(0);
    channel.receive(hello_frame(), 10);

    channel.close(20, "user closed the window");
    EXPECT_EQ(channel.session().state(), GuestSessionState::Closed);
    EXPECT_EQ(channel.session().snapshot().recovery, GuestRecoveryKind::None);
    EXPECT_EQ(channel.buffered_bytes(), 0U);

    channel.reset();
    EXPECT_EQ(channel.session().state(), GuestSessionState::Idle);
    EXPECT_EQ(channel.buffered_bytes(), 0U);
}

TEST(GuestChannel, EmptyChunkIsIgnored) {
    GuestChannel channel(fast_policy());
    channel.open(0);
    EXPECT_TRUE(channel.receive({}, 10).ok());
    EXPECT_EQ(channel.buffered_bytes(), 0U);
    EXPECT_EQ(channel.session().state(), GuestSessionState::AwaitingHello);
}
