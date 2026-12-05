#include "veldroid/protocol/guest_session.hpp"

#include <limits>
#include <utility>

namespace veldroid::protocol {
namespace {

void merge_issues(core::ValidationReport& target, const core::ValidationReport& source) {
    for (const auto& issue : source.issues()) {
        target.add(issue.severity, issue.code, issue.message);
    }
}

std::uint64_t saturating_add(std::uint64_t left, std::uint64_t right) {
    if (left > std::numeric_limits<std::uint64_t>::max() - right) {
        return std::numeric_limits<std::uint64_t>::max();
    }
    return left + right;
}

} // namespace

std::string_view to_string(GuestSessionState state) {
    switch (state) {
    case GuestSessionState::Idle:
        return "idle";
    case GuestSessionState::AwaitingHello:
        return "awaiting_hello";
    case GuestSessionState::Booting:
        return "booting";
    case GuestSessionState::Ready:
        return "ready";
    case GuestSessionState::ShuttingDown:
        return "shutting_down";
    case GuestSessionState::Faulted:
        return "faulted";
    case GuestSessionState::Hung:
        return "hung";
    case GuestSessionState::ConnectionFailed:
        return "connection_failed";
    case GuestSessionState::Closed:
        return "closed";
    }
    return "unknown";
}

std::string_view to_string(GuestRecoveryKind kind) {
    switch (kind) {
    case GuestRecoveryKind::None:
        return "none";
    case GuestRecoveryKind::Reconnect:
        return "reconnect";
    case GuestRecoveryKind::Restart:
        return "restart";
    case GuestRecoveryKind::ForceStop:
        return "force_stop";
    }
    return "unknown";
}

GuestRecovery recovery_for(const GuestSessionSnapshot& snapshot) {
    GuestRecovery recovery;
    recovery.kind = snapshot.recovery;

    const std::string reason =
        snapshot.reason.empty() ? std::string("The guest session ended.") : snapshot.reason;

    switch (recovery.kind) {
    case GuestRecoveryKind::None:
        return recovery;
    case GuestRecoveryKind::Reconnect:
        recovery.summary = "Reconnect to the guest";
        recovery.detail =
            reason +
            " Check that the emulator is running and that the guest channel is configured, "
            "then reconnect.";
        return recovery;
    case GuestRecoveryKind::Restart:
        recovery.summary = "Restart the instance";
        recovery.detail = reason +
                          " Stop the instance and start it again. If it repeats, open "
                          "diagnostics.";
        return recovery;
    case GuestRecoveryKind::ForceStop:
        recovery.summary = "Force stop the instance";
        recovery.detail = reason +
                          " The guest did not finish shutting down. Force stop the instance.";
        return recovery;
    }
    return recovery;
}

GuestSession::GuestSession(GuestSessionPolicy policy) : policy_(policy) {}

GuestSessionState GuestSession::state() const {
    return snapshot_.state;
}

const GuestSessionSnapshot& GuestSession::snapshot() const {
    return snapshot_;
}

const GuestSessionPolicy& GuestSession::policy() const {
    return policy_;
}

std::optional<std::uint64_t> GuestSession::deadline_ms() const {
    return deadline_ms_;
}

bool GuestSession::terminal() const {
    switch (snapshot_.state) {
    case GuestSessionState::Faulted:
    case GuestSessionState::Hung:
    case GuestSessionState::ConnectionFailed:
    case GuestSessionState::Closed:
        return true;
    default:
        return false;
    }
}

core::ValidationReport GuestSession::open(std::uint64_t now_ms) {
    core::ValidationReport report;
    if (snapshot_.state != GuestSessionState::Idle) {
        report.info("session.reopened", "session was reset by a new open");
    }

    snapshot_ = GuestSessionSnapshot{};
    snapshot_.state = GuestSessionState::AwaitingHello;
    snapshot_.opened_at_ms = now_ms;
    snapshot_.state_since_ms = now_ms;
    now_ms_ = now_ms;
    deadline_ms_ = saturating_add(now_ms, policy_.hello_timeout_ms);
    return report;
}

core::ValidationReport GuestSession::handle(const Envelope& envelope,
                                            std::uint64_t now_ms) {
    core::ValidationReport report;
    advance_clock(now_ms, report);
    const auto now = now_ms_;

    if (snapshot_.state == GuestSessionState::Idle) {
        report.warning("session.not_open",
                       "message ignored before the channel was opened");
        return report;
    }

    if (terminal()) {
        report.warning("session.terminal",
                       "message ignored after the session ended");
        return report;
    }

    const auto validation = validate(envelope);
    merge_issues(report, validation);
    if (!validation.ok()) {
        report.error("session.protocol_fault",
                     "invalid message faulted the session");
        fault(now, "invalid message");
        return report;
    }

    // Messages before the handshake are ignored without consuming their
    // sequence, so a late but valid hello is still accepted.
    if (snapshot_.state == GuestSessionState::AwaitingHello &&
        envelope.type != MessageType::Hello) {
        report.warning("session.hello_required",
                       "message before hello was ignored");
        return report;
    }

    if (envelope.sequence <= snapshot_.last_guest_sequence) {
        report.warning("session.sequence",
                       "guest sequence did not increase; message ignored");
        return report;
    }
    snapshot_.last_guest_sequence = envelope.sequence;

    switch (snapshot_.state) {
    case GuestSessionState::AwaitingHello:
        accept_hello(envelope, now, report);
        break;
    case GuestSessionState::Booting:
    case GuestSessionState::Ready:
    case GuestSessionState::ShuttingDown:
        accept_regular(envelope, now, report);
        break;
    case GuestSessionState::Idle:
    case GuestSessionState::Faulted:
    case GuestSessionState::Hung:
    case GuestSessionState::ConnectionFailed:
    case GuestSessionState::Closed:
        break;
    }

    return report;
}

core::ValidationReport GuestSession::tick(std::uint64_t now_ms) {
    core::ValidationReport report;
    advance_clock(now_ms, report);

    if (!deadline_ms_ || terminal() || snapshot_.state == GuestSessionState::Idle) {
        return report;
    }
    if (now_ms_ < *deadline_ms_) {
        return report;
    }

    switch (snapshot_.state) {
    case GuestSessionState::AwaitingHello: {
        const auto reason =
            "guest did not send hello within " +
            std::to_string(policy_.hello_timeout_ms) + " ms";
        report.error("session.timeout", reason);
        transition(GuestSessionState::Hung, now_ms_, reason,
                   GuestRecoveryKind::Reconnect);
        break;
    }
    case GuestSessionState::Booting: {
        const auto reason =
            "boot did not become ready within " +
            std::to_string(policy_.ready_timeout_ms) + " ms";
        report.error("session.timeout", reason);
        transition(GuestSessionState::Hung, now_ms_, reason, GuestRecoveryKind::Restart);
        break;
    }
    case GuestSessionState::ShuttingDown: {
        const auto reason =
            "guest did not finish shutting down within " +
            std::to_string(policy_.shutdown_timeout_ms) + " ms";
        report.error("session.timeout", reason);
        transition(GuestSessionState::Hung, now_ms_, reason,
                   GuestRecoveryKind::ForceStop);
        break;
    }
    case GuestSessionState::Idle:
    case GuestSessionState::Ready:
    case GuestSessionState::Faulted:
    case GuestSessionState::Hung:
    case GuestSessionState::ConnectionFailed:
    case GuestSessionState::Closed:
        break;
    }

    return report;
}

core::ValidationReport GuestSession::close(std::uint64_t now_ms, std::string reason) {
    core::ValidationReport report;
    advance_clock(now_ms, report);

    if (snapshot_.state == GuestSessionState::Idle) {
        report.warning("session.not_open",
                       "close ignored; the session was never opened");
        return report;
    }

    transition(GuestSessionState::Closed, now_ms_,
               reason.empty() ? std::string("closed by host") : std::move(reason));
    return report;
}

core::ValidationReport GuestSession::connection_failed(std::uint64_t now_ms,
                                                        std::string reason) {
    core::ValidationReport report;
    advance_clock(now_ms, report);

    if (terminal()) {
        report.warning("session.terminal",
                       "connection failure ignored after the session ended");
        return report;
    }

    if (reason.empty()) {
        reason = "guest channel could not be opened";
    }
    report.error("session.connection_failed", reason);
    transition(GuestSessionState::ConnectionFailed, now_ms_, std::move(reason),
               GuestRecoveryKind::Reconnect);
    return report;
}

void GuestSession::reset() {
    snapshot_ = GuestSessionSnapshot{};
    deadline_ms_.reset();
    now_ms_ = 0;
}

void GuestSession::advance_clock(std::uint64_t now_ms,
                                 core::ValidationReport& report) {
    if (now_ms < now_ms_) {
        report.warning("session.clock",
                       "clock moved backwards; the previous time was kept");
        return;
    }
    now_ms_ = now_ms;
}

void GuestSession::transition(GuestSessionState state, std::uint64_t now_ms,
                              std::string reason, GuestRecoveryKind recovery) {
    snapshot_.state = state;
    snapshot_.state_since_ms = now_ms;
    snapshot_.reason = std::move(reason);
    snapshot_.recovery = recovery;
    deadline_ms_.reset();
}

void GuestSession::fault(std::uint64_t now_ms, std::string reason) {
    transition(GuestSessionState::Faulted, now_ms, std::move(reason),
               GuestRecoveryKind::Restart);
}

void GuestSession::accept_hello(const Envelope& envelope, std::uint64_t now_ms,
                                core::ValidationReport& report) {
    auto hello = parse_hello(envelope.payload, report);
    if (!hello) {
        report.error("session.protocol_fault", "hello could not be parsed");
        fault(now_ms, "invalid hello");
        return;
    }

    snapshot_.hello = std::move(*hello);
    snapshot_.boot_stage = BootStage::Booting;
    snapshot_.boot_detail.clear();
    transition(GuestSessionState::Booting, now_ms, {});
    deadline_ms_ = saturating_add(now_ms, policy_.ready_timeout_ms);
}

void GuestSession::accept_regular(const Envelope& envelope, std::uint64_t now_ms,
                                  core::ValidationReport& report) {
    switch (envelope.type) {
    case MessageType::Hello:
        report.warning("session.duplicate_hello", "duplicate hello ignored");
        break;
    case MessageType::BootState:
        accept_boot_state(envelope, now_ms, report);
        break;
    case MessageType::Health:
        accept_health(envelope, report);
        break;
    case MessageType::Ack:
        report.warning("session.unexpected_ack",
                       "ack ignored; protocol v1 defines no host requests");
        break;
    }
}

void GuestSession::accept_boot_state(const Envelope& envelope, std::uint64_t now_ms,
                                     core::ValidationReport& report) {
    auto status = parse_boot_state(envelope.payload, report);
    if (!status) {
        report.error("session.protocol_fault", "boot_state could not be parsed");
        fault(now_ms, "invalid boot_state");
        return;
    }

    snapshot_.boot_stage = status->stage;
    snapshot_.boot_detail = status->detail;

    switch (status->stage) {
    case BootStage::Faulted:
        transition(GuestSessionState::Faulted, now_ms,
                   status->detail.empty()
                       ? std::string("guest reported faulted")
                       : status->detail,
                   GuestRecoveryKind::Restart);
        break;
    case BootStage::ShuttingDown:
        if (snapshot_.state == GuestSessionState::ShuttingDown) {
            break;
        }
        transition(GuestSessionState::ShuttingDown, now_ms, {});
        deadline_ms_ = saturating_add(now_ms, policy_.shutdown_timeout_ms);
        break;
    case BootStage::Booting:
        if (snapshot_.state == GuestSessionState::Booting) {
            // Progress detail only; never extend the boot deadline.
            break;
        }
        if (snapshot_.state == GuestSessionState::Ready ||
            snapshot_.state == GuestSessionState::ShuttingDown) {
            ++snapshot_.reboots;
            report.warning("session.reboot", "guest returned to booting");
        }
        transition(GuestSessionState::Booting, now_ms, {});
        deadline_ms_ = saturating_add(now_ms, policy_.ready_timeout_ms);
        break;
    case BootStage::Ready:
        if (snapshot_.state == GuestSessionState::ShuttingDown) {
            report.warning("session.ready_during_shutdown",
                           "ready ignored while shutting down");
            break;
        }
        if (snapshot_.state != GuestSessionState::Ready) {
            transition(GuestSessionState::Ready, now_ms, {});
        }
        break;
    }
}

void GuestSession::accept_health(const Envelope& envelope,
                                 core::ValidationReport& report) {
    auto health = parse_health(envelope.payload, report);
    if (!health) {
        report.error("session.protocol_fault", "health could not be parsed");
        fault(now_ms_, "invalid health");
        return;
    }
    snapshot_.health = std::move(*health);
}

} // namespace veldroid::protocol
