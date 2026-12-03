#pragma once

#include "veldroid/core/validation.hpp"
#include "veldroid/protocol/control_channel.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace veldroid::protocol {

enum class GuestSessionState {
    Idle,
    AwaitingHello,
    Booting,
    Ready,
    ShuttingDown,
    Faulted,
    Hung,
    Closed,
};

[[nodiscard]] std::string_view to_string(GuestSessionState state);

/// Timeouts are policy, not protocol. The defaults are starting points; a real
/// boot on reference hardware must confirm or replace them.
struct GuestSessionPolicy {
    std::uint64_t hello_timeout_ms = 10'000;
    std::uint64_t ready_timeout_ms = 120'000;
    std::uint64_t shutdown_timeout_ms = 30'000;
};

struct GuestSessionSnapshot {
    GuestSessionState state = GuestSessionState::Idle;
    std::optional<Hello> hello;
    BootStage boot_stage = BootStage::Booting;
    std::string boot_detail;
    std::optional<Health> health;
    std::uint64_t last_guest_sequence = 0;
    /// Number of times the guest went from ready/shutting down back to booting.
    std::uint64_t reboots = 0;
    std::uint64_t opened_at_ms = 0;
    std::uint64_t state_since_ms = 0;
    /// Populated for faults, hangs and host closes. Empty otherwise.
    std::string reason;
};

/// Host-side boot detection for one guest channel.
///
/// Deliberately free of threads and wall-clock calls: the caller supplies a
/// monotonic millisecond timestamp. That makes every transition testable and
/// lets the service drive it from its own scheduler.
///
/// The session consumes envelopes that have already been decoded (and normally
/// already dropped if invalid by `FrameDecoder`). It validates again before
/// acting, so a direct caller cannot bypass the checks.
class GuestSession {
public:
    explicit GuestSession(GuestSessionPolicy policy = {});

    [[nodiscard]] GuestSessionState state() const;
    [[nodiscard]] const GuestSessionSnapshot& snapshot() const;
    [[nodiscard]] const GuestSessionPolicy& policy() const;

    /// Active deadline, empty in Idle, Ready, Faulted, Hung and Closed.
    [[nodiscard]] std::optional<std::uint64_t> deadline_ms() const;

    /// True once the session can only be recovered by reopening it.
    [[nodiscard]] bool terminal() const;

    /// Attaches the channel and waits for `hello`. Reopening resets the session.
    core::ValidationReport open(std::uint64_t now_ms);

    /// Feeds one guest message.
    core::ValidationReport handle(const Envelope& envelope, std::uint64_t now_ms);

    /// Advances timeouts. Call regularly; this never blocks.
    core::ValidationReport tick(std::uint64_t now_ms);

    /// Host-initiated close. The session stays Closed until reopened.
    core::ValidationReport close(std::uint64_t now_ms, std::string reason = {});

    void reset();

private:
    void advance_clock(std::uint64_t now_ms, core::ValidationReport& report);
    void transition(GuestSessionState state, std::uint64_t now_ms, std::string reason);
    void fault(std::uint64_t now_ms, std::string reason);
    void accept_hello(const Envelope& envelope, std::uint64_t now_ms,
                      core::ValidationReport& report);
    void accept_regular(const Envelope& envelope, std::uint64_t now_ms,
                        core::ValidationReport& report);
    void accept_boot_state(const Envelope& envelope, std::uint64_t now_ms,
                           core::ValidationReport& report);
    void accept_health(const Envelope& envelope, core::ValidationReport& report);

    GuestSessionPolicy policy_;
    GuestSessionSnapshot snapshot_;
    std::optional<std::uint64_t> deadline_ms_;
    std::uint64_t now_ms_ = 0;
};

} // namespace veldroid::protocol
