#include "veldroid/protocol/guest_session.hpp"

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
using protocol::Envelope;
using protocol::GuestSession;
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

Envelope hello_envelope(std::uint64_t sequence = 1) {
    protocol::Hello hello;
    hello.image_version = "aosp_x86_64-15.0.0_r1";
    hello.android_api_level = 35;
    hello.capabilities = {"input", "health"};
    return protocol::make_message(MessageType::Hello, sequence,
                                  protocol::make_hello(hello));
}

Envelope boot_envelope(BootStage stage, std::uint64_t sequence,
                       std::string detail = {}) {
    BootStatus status;
    status.stage = stage;
    status.detail = std::move(detail);
    return protocol::make_message(MessageType::BootState, sequence,
                                  protocol::make_boot_state(status));
}

Envelope health_envelope(std::uint64_t uptime, std::uint64_t sequence) {
    protocol::Health health;
    health.uptime_seconds = uptime;
    return protocol::make_message(MessageType::Health, sequence,
                                  protocol::make_health(health));
}

GuestSessionPolicy fast_policy() {
    GuestSessionPolicy policy;
    policy.hello_timeout_ms = 1'000;
    policy.ready_timeout_ms = 5'000;
    policy.shutdown_timeout_ms = 2'000;
    return policy;
}

/// Opens a session and completes the handshake, so tests start from Booting.
GuestSession started_session(GuestSessionPolicy policy = fast_policy()) {
    GuestSession session(policy);
    session.open(0);
    const auto report = session.handle(hello_envelope(), 100);
    EXPECT_TRUE(report.ok()) << "handshake should not fail";
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
    return session;
}

} // namespace

TEST(GuestSession, StateNamesAreStable) {
    EXPECT_EQ(protocol::to_string(GuestSessionState::Idle), "idle");
    EXPECT_EQ(protocol::to_string(GuestSessionState::AwaitingHello),
              "awaiting_hello");
    EXPECT_EQ(protocol::to_string(GuestSessionState::Booting), "booting");
    EXPECT_EQ(protocol::to_string(GuestSessionState::Ready), "ready");
    EXPECT_EQ(protocol::to_string(GuestSessionState::ShuttingDown),
              "shutting_down");
    EXPECT_EQ(protocol::to_string(GuestSessionState::Faulted), "faulted");
    EXPECT_EQ(protocol::to_string(GuestSessionState::Hung), "hung");
    EXPECT_EQ(protocol::to_string(GuestSessionState::ConnectionFailed),
              "connection_failed");
    EXPECT_EQ(protocol::to_string(GuestSessionState::Closed), "closed");

    EXPECT_EQ(protocol::to_string(protocol::GuestRecoveryKind::None), "none");
    EXPECT_EQ(protocol::to_string(protocol::GuestRecoveryKind::Reconnect),
              "reconnect");
    EXPECT_EQ(protocol::to_string(protocol::GuestRecoveryKind::Restart), "restart");
    EXPECT_EQ(protocol::to_string(protocol::GuestRecoveryKind::ForceStop),
              "force_stop");
}

TEST(GuestSession, StartsIdle) {
    const GuestSession session;
    EXPECT_EQ(session.state(), GuestSessionState::Idle);
    EXPECT_FALSE(session.deadline_ms().has_value());
    EXPECT_FALSE(session.terminal());
    EXPECT_EQ(session.snapshot().last_guest_sequence, 0U);
    EXPECT_FALSE(session.snapshot().hello.has_value());
}

TEST(GuestSession, OpenWaitsForHelloWithDeadline) {
    GuestSession session(fast_policy());
    const auto report = session.open(500);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::AwaitingHello);
    EXPECT_EQ(session.snapshot().opened_at_ms, 500U);
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), 1'500U);
}

TEST(GuestSession, TickBeforeDeadlineKeepsWaiting) {
    GuestSession session(fast_policy());
    session.open(0);
    const auto report = session.tick(999);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::AwaitingHello);
}

TEST(GuestSession, MissingHelloHangsAtDeadline) {
    GuestSession session(fast_policy());
    session.open(0);
    const auto report = session.tick(1'000);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "session.timeout"));
    EXPECT_EQ(session.state(), GuestSessionState::Hung);
    EXPECT_TRUE(session.terminal());
    EXPECT_FALSE(session.deadline_ms().has_value());
    EXPECT_FALSE(session.snapshot().reason.empty());
}

TEST(GuestSession, HelloMovesToBootingAndArmsReadyDeadline) {
    GuestSession session(fast_policy());
    session.open(0);
    const auto report = session.handle(hello_envelope(1), 100);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
    ASSERT_TRUE(session.snapshot().hello.has_value());
    EXPECT_EQ(session.snapshot().hello->android_api_level, 35);
    EXPECT_EQ(session.snapshot().last_guest_sequence, 1U);
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), 5'100U);
}

TEST(GuestSession, SlowBootHangsAtReadyDeadline) {
    GuestSession session(fast_policy());
    session.open(0);
    session.handle(hello_envelope(1), 100);

    EXPECT_TRUE(session.tick(5'099).ok());
    EXPECT_EQ(session.state(), GuestSessionState::Booting);

    const auto report = session.tick(5'100);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "session.timeout"));
    EXPECT_EQ(session.state(), GuestSessionState::Hung);
}

TEST(GuestSession, ReadyClearsDeadlineAndIsNotTerminal) {
    GuestSession session = started_session();
    const auto report = session.handle(boot_envelope(BootStage::Ready, 2), 200);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::Ready);
    EXPECT_FALSE(session.deadline_ms().has_value());
    EXPECT_FALSE(session.terminal());

    // Time no longer matters once ready.
    EXPECT_TRUE(session.tick(10'000'000).ok());
    EXPECT_EQ(session.state(), GuestSessionState::Ready);
}

TEST(GuestSession, BootingProgressDoesNotExtendDeadline) {
    GuestSession session = started_session();
    ASSERT_EQ(*session.deadline_ms(), 5'100U);

    const auto report = session.handle(
        boot_envelope(BootStage::Booting, 2, "mounting system"), 300);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
    EXPECT_EQ(session.snapshot().boot_detail, "mounting system");
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), 5'100U);
}

TEST(GuestSession, ReadyThenBootingCountsAReboot) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Ready, 2), 200);
    ASSERT_EQ(session.snapshot().reboots, 0U);

    const auto report = session.handle(boot_envelope(BootStage::Booting, 3), 300);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.reboot"));
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
    EXPECT_EQ(session.snapshot().reboots, 1U);
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), 5'300U);
}

TEST(GuestSession, ShuttingDownArmsShutdownDeadline) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Ready, 2), 200);
    session.handle(boot_envelope(BootStage::ShuttingDown, 3), 300);
    EXPECT_EQ(session.state(), GuestSessionState::ShuttingDown);
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), 2'300U);

    EXPECT_TRUE(session.tick(2'299).ok());
    const auto report = session.tick(2'300);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "session.timeout"));
    EXPECT_EQ(session.state(), GuestSessionState::Hung);
}

TEST(GuestSession, ReadyDuringShutdownIsIgnoredWithWarning) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::ShuttingDown, 2), 200);
    ASSERT_EQ(session.state(), GuestSessionState::ShuttingDown);

    const auto report = session.handle(boot_envelope(BootStage::Ready, 4), 300);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.ready_during_shutdown"));
    EXPECT_EQ(session.state(), GuestSessionState::ShuttingDown);
    EXPECT_EQ(session.snapshot().boot_stage, BootStage::Ready);
}

TEST(GuestSession, FaultedStageIsTerminalAndKeepsDetail) {
    GuestSession session = started_session();
    const auto report =
        session.handle(boot_envelope(BootStage::Faulted, 2, "init died"), 200);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::Faulted);
    EXPECT_TRUE(session.terminal());
    EXPECT_FALSE(session.deadline_ms().has_value());
    EXPECT_EQ(session.snapshot().reason, "init died");
}

TEST(GuestSession, FaultedWithoutDetailStillExplainsItself) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Faulted, 2), 200);
    EXPECT_EQ(session.state(), GuestSessionState::Faulted);
    EXPECT_FALSE(session.snapshot().reason.empty());
}

TEST(GuestSession, MessagesAfterTerminalStateAreIgnored) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Faulted, 2), 200);

    const auto report = session.handle(health_envelope(9, 3), 300);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.terminal"));
    EXPECT_EQ(session.state(), GuestSessionState::Faulted);
    EXPECT_FALSE(session.snapshot().health.has_value());
}

TEST(GuestSession, InvalidMessageFaultsTheSession) {
    GuestSession session(fast_policy());
    session.open(0);

    // hello with an empty image version is structurally valid but semantically
    // invalid, so validate() must reject it and the session must fault.
    protocol::Hello hello;
    hello.image_version.clear();
    hello.android_api_level = 35;
    const auto bad = protocol::make_message(MessageType::Hello, 1,
                                            protocol::make_hello(hello));

    const auto report = session.handle(bad, 100);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.hello.image_version"));
    EXPECT_TRUE(has_code(report, "session.protocol_fault"));
    EXPECT_EQ(session.state(), GuestSessionState::Faulted);
}

TEST(GuestSession, SequenceZeroFaultsTheSession) {
    GuestSession session = started_session();
    auto message = health_envelope(5, 0);
    const auto report = session.handle(message, 300);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.envelope.sequence"));
    EXPECT_EQ(session.state(), GuestSessionState::Faulted);
}

TEST(GuestSession, UnsupportedVersionFaultsTheSession) {
    GuestSession session = started_session();
    auto message = health_envelope(5, 2);
    message.protocol_version = protocol::kProtocolVersion + 1;

    const auto report = session.handle(message, 300);
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.version"));
    EXPECT_EQ(session.state(), GuestSessionState::Faulted);
}

TEST(GuestSession, MessageBeforeHelloIsIgnoredWithoutConsumingSequence) {
    GuestSession session(fast_policy());
    session.open(0);

    const auto ignored = session.handle(health_envelope(3, 1), 100);
    EXPECT_TRUE(ignored.ok());
    EXPECT_TRUE(has_code(ignored, "session.hello_required"));
    EXPECT_EQ(session.state(), GuestSessionState::AwaitingHello);
    EXPECT_EQ(session.snapshot().last_guest_sequence, 0U);

    // Sequence 1 is still available for the real handshake.
    const auto hello = session.handle(hello_envelope(1), 200);
    EXPECT_TRUE(hello.ok());
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
}

TEST(GuestSession, StaleSequenceIsIgnored) {
    GuestSession session = started_session();
    session.handle(health_envelope(3, 2), 200);
    ASSERT_TRUE(session.snapshot().health.has_value());
    const auto uptime = session.snapshot().health->uptime_seconds;

    const auto report = session.handle(health_envelope(99, 2), 300);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.sequence"));
    ASSERT_TRUE(session.snapshot().health.has_value());
    EXPECT_EQ(session.snapshot().health->uptime_seconds, uptime);
}

TEST(GuestSession, DuplicateHelloIsIgnored) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Ready, 2), 200);
    ASSERT_EQ(session.state(), GuestSessionState::Ready);

    const auto report = session.handle(hello_envelope(3), 300);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.duplicate_hello"));
    EXPECT_EQ(session.state(), GuestSessionState::Ready);
}

TEST(GuestSession, AckIsUnexpectedInVersionOne) {
    GuestSession session = started_session();
    protocol::Ack ack;
    ack.request_sequence = 1;
    const auto message = protocol::make_message(MessageType::Ack, 2,
                                                protocol::make_ack(ack));

    const auto report = session.handle(message, 200);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.unexpected_ack"));
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
}

TEST(GuestSession, HealthIsStoredOnTheSnapshot) {
    GuestSession session = started_session();
    const auto report = session.handle(health_envelope(42, 2), 200);
    EXPECT_TRUE(report.ok());
    ASSERT_TRUE(session.snapshot().health.has_value());
    EXPECT_EQ(session.snapshot().health->uptime_seconds, 42U);
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
}

TEST(GuestSession, CloseEndsTheSession) {
    GuestSession session = started_session();
    const auto report = session.close(400);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::Closed);
    EXPECT_TRUE(session.terminal());
    EXPECT_FALSE(session.deadline_ms().has_value());
    EXPECT_FALSE(session.snapshot().reason.empty());
}

TEST(GuestSession, CloseKeepsAProvidedReason) {
    GuestSession session = started_session();
    session.close(400, "user closed the window");
    EXPECT_EQ(session.snapshot().reason, "user closed the window");
}

TEST(GuestSession, CloseOnIdleOnlyWarns) {
    GuestSession session;
    const auto report = session.close(10);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.not_open"));
    EXPECT_EQ(session.state(), GuestSessionState::Idle);
}

TEST(GuestSession, ReopenResetsStateButCanReportIt) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Faulted, 2, "boom"), 200);
    ASSERT_EQ(session.state(), GuestSessionState::Faulted);

    const auto report = session.open(1'000);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.reopened"));
    EXPECT_EQ(session.state(), GuestSessionState::AwaitingHello);
    EXPECT_FALSE(session.snapshot().hello.has_value());
    EXPECT_EQ(session.snapshot().reboots, 0U);
    EXPECT_EQ(session.snapshot().last_guest_sequence, 0U);
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), 2'000U);
}

TEST(GuestSession, ResetReturnsToIdle) {
    GuestSession session = started_session();
    session.reset();
    EXPECT_EQ(session.state(), GuestSessionState::Idle);
    EXPECT_FALSE(session.deadline_ms().has_value());
    EXPECT_FALSE(session.snapshot().hello.has_value());
}

TEST(GuestSession, BackwardsClockWarnsWithoutMovingDeadlines) {
    GuestSession session(fast_policy());
    session.open(1'000);
    ASSERT_EQ(*session.deadline_ms(), 2'000U);

    const auto report = session.handle(hello_envelope(1), 500);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.clock"));
    EXPECT_EQ(session.state(), GuestSessionState::Booting);
    EXPECT_EQ(session.snapshot().opened_at_ms, 1'000U);
    EXPECT_EQ(session.snapshot().state_since_ms, 1'000U);
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), 6'000U);
}

TEST(GuestSession, DeadlineArithmeticSaturates) {
    GuestSessionPolicy policy;
    policy.hello_timeout_ms = 10;
    GuestSession session(policy);
    session.open(UINT64_MAX - 5U);
    ASSERT_TRUE(session.deadline_ms().has_value());
    EXPECT_EQ(*session.deadline_ms(), UINT64_MAX);

    const auto report = session.tick(UINT64_MAX);
    EXPECT_FALSE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::Hung);
}

TEST(GuestSession, ConnectionFailureIsTerminalAndDiagnosable) {
    GuestSession session;
    const auto report = session.connection_failed(100, "named pipe open failed");
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "session.connection_failed"));
    EXPECT_EQ(session.state(), GuestSessionState::ConnectionFailed);
    EXPECT_TRUE(session.terminal());
    EXPECT_FALSE(session.deadline_ms().has_value());
    EXPECT_EQ(session.snapshot().reason, "named pipe open failed");
    EXPECT_EQ(session.snapshot().recovery, protocol::GuestRecoveryKind::Reconnect);

    const auto recovery = protocol::recovery_for(session.snapshot());
    EXPECT_TRUE(recovery.needed());
    EXPECT_EQ(recovery.kind, protocol::GuestRecoveryKind::Reconnect);
    EXPECT_EQ(recovery.summary, "Reconnect to the guest");
    EXPECT_NE(recovery.detail.find("named pipe open failed"), std::string::npos);
}

TEST(GuestSession, ConnectionFailureWithoutReasonStillExplainsItself) {
    GuestSession session;
    session.connection_failed(0, {});
    EXPECT_EQ(session.snapshot().reason, "guest channel could not be opened");
    EXPECT_FALSE(protocol::recovery_for(session.snapshot()).detail.empty());
}

TEST(GuestSession, InvalidMessageCannotRewriteAConnectionFailure) {
    GuestSession session;
    session.connection_failed(0, "connect refused");

    auto bad = health_envelope(1, 0);
    const auto report = session.handle(bad, 10);
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(has_code(report, "session.terminal"));
    EXPECT_EQ(session.state(), GuestSessionState::ConnectionFailed);
    EXPECT_EQ(session.snapshot().reason, "connect refused");
}

TEST(GuestSession, ConnectionFailureAfterReadyKeepsTheHandshake) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Ready, 2), 200);
    ASSERT_EQ(session.state(), GuestSessionState::Ready);

    session.connection_failed(300, "read failed");
    EXPECT_EQ(session.state(), GuestSessionState::ConnectionFailed);
    ASSERT_TRUE(session.snapshot().hello.has_value());
    EXPECT_EQ(session.snapshot().reason, "read failed");
}

TEST(GuestSession, ReopenRecoversFromConnectionFailure) {
    GuestSession session(fast_policy());
    session.connection_failed(0, "connect refused");

    const auto report = session.open(100);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(session.state(), GuestSessionState::AwaitingHello);
    EXPECT_EQ(session.snapshot().recovery, protocol::GuestRecoveryKind::None);
    EXPECT_TRUE(session.snapshot().reason.empty());
}

TEST(GuestSession, RecoveryAdviceForStartupHangIsReconnect) {
    GuestSession session(fast_policy());
    session.open(0);
    session.tick(1'000);
    ASSERT_EQ(session.state(), GuestSessionState::Hung);
    EXPECT_EQ(session.snapshot().recovery, protocol::GuestRecoveryKind::Reconnect);

    const auto recovery = protocol::recovery_for(session.snapshot());
    EXPECT_EQ(recovery.summary, "Reconnect to the guest");
    EXPECT_NE(recovery.detail.find("hello"), std::string::npos);
}

TEST(GuestSession, RecoveryAdviceForBootHangIsRestart) {
    GuestSession session = started_session();
    session.tick(5'100);
    ASSERT_EQ(session.state(), GuestSessionState::Hung);
    EXPECT_EQ(session.snapshot().recovery, protocol::GuestRecoveryKind::Restart);

    const auto recovery = protocol::recovery_for(session.snapshot());
    EXPECT_EQ(recovery.summary, "Restart the instance");
    EXPECT_NE(recovery.detail.find("boot did not become ready"), std::string::npos);
}

TEST(GuestSession, RecoveryAdviceForShutdownHangIsForceStop) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::ShuttingDown, 2), 200);
    session.tick(2'300);
    ASSERT_EQ(session.state(), GuestSessionState::Hung);
    EXPECT_EQ(session.snapshot().recovery, protocol::GuestRecoveryKind::ForceStop);

    const auto recovery = protocol::recovery_for(session.snapshot());
    EXPECT_EQ(recovery.summary, "Force stop the instance");
}

TEST(GuestSession, RecoveryAdviceForFaultedIsRestart) {
    GuestSession session = started_session();
    session.handle(boot_envelope(BootStage::Faulted, 2, "init died"), 200);
    ASSERT_EQ(session.state(), GuestSessionState::Faulted);
    EXPECT_EQ(session.snapshot().recovery, protocol::GuestRecoveryKind::Restart);
    EXPECT_EQ(protocol::recovery_for(session.snapshot()).summary,
              "Restart the instance");
}

TEST(GuestSession, RunningAndClosedSessionsHaveNoRecovery) {
    GuestSession running = started_session();
    EXPECT_FALSE(protocol::recovery_for(running.snapshot()).needed());

    running.close(300);
    EXPECT_EQ(running.snapshot().recovery, protocol::GuestRecoveryKind::None);
    EXPECT_FALSE(protocol::recovery_for(running.snapshot()).needed());
}
