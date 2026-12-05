#include "veldroid/protocol/guest_channel.hpp"

#include <utility>

namespace veldroid::protocol {
namespace {

void merge_issues(core::ValidationReport& target, const core::ValidationReport& source) {
    for (const auto& issue : source.issues()) {
        target.add(issue.severity, issue.code, issue.message);
    }
}

bool resets_stream(std::string_view code) {
    return code == "protocol.frame.empty" || code == "protocol.frame.too_large";
}

} // namespace

GuestChannel::GuestChannel(GuestSessionPolicy policy) : session_(policy) {}

core::ValidationReport GuestChannel::open(std::uint64_t now_ms) {
    decoder_.reset();
    return session_.open(now_ms);
}

core::ValidationReport GuestChannel::fail_connection(std::uint64_t now_ms,
                                                     std::string reason) {
    decoder_.reset();
    return session_.connection_failed(now_ms, std::move(reason));
}

core::ValidationReport GuestChannel::receive(std::string_view bytes,
                                             std::uint64_t now_ms) {
    core::ValidationReport report;
    if (bytes.empty()) {
        return report;
    }

    if (session_.state() == GuestSessionState::Idle) {
        report.warning("channel.not_open",
                       "bytes ignored before the channel was opened");
        return report;
    }
    if (session_.terminal()) {
        report.warning("channel.terminal",
                       "bytes ignored after the session ended");
        return report;
    }

    decoder_.append(bytes);

    core::ValidationReport frame_report;
    auto messages = decoder_.drain(frame_report);

    bool lost = false;
    std::string lost_reason;
    for (const auto& issue : frame_report.issues()) {
        if (issue.severity == core::Severity::Error && resets_stream(issue.code)) {
            lost = true;
            lost_reason = issue.message;
        }
    }
    merge_issues(report, frame_report);

    for (auto& message : messages) {
        merge_issues(report, session_.handle(message, now_ms));
    }

    if (session_.terminal()) {
        // No more bytes will be accepted; do not retain a partial frame.
        decoder_.reset();
    }

    if (lost) {
        merge_issues(report, session_.connection_failed(
                                 now_ms, "guest frame stream was reset: " + lost_reason));
    }
    return report;
}

core::ValidationReport GuestChannel::tick(std::uint64_t now_ms) {
    auto report = session_.tick(now_ms);
    if (session_.terminal()) {
        decoder_.reset();
    }
    return report;
}

core::ValidationReport GuestChannel::close(std::uint64_t now_ms, std::string reason) {
    decoder_.reset();
    return session_.close(now_ms, std::move(reason));
}

void GuestChannel::reset() {
    decoder_.reset();
    session_.reset();
}

const GuestSession& GuestChannel::session() const {
    return session_;
}

GuestSession& GuestChannel::session() {
    return session_;
}

std::size_t GuestChannel::buffered_bytes() const {
    return decoder_.buffered_bytes();
}

} // namespace veldroid::protocol
