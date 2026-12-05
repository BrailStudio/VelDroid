#pragma once

#include "veldroid/core/validation.hpp"
#include "veldroid/protocol/control_channel.hpp"
#include "veldroid/protocol/guest_session.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace veldroid::protocol {

/// Joins a raw guest byte stream to `FrameDecoder` and `GuestSession`.
///
/// The service owns one channel per QEMU instance. It feeds bytes read from the
/// transport, advances timeouts with `tick()`, and observes `session()`. This
/// class does not own an OS handle, spawn a thread or block; the byte transport
/// itself is not implemented in this repository yet.
class GuestChannel {
public:
    explicit GuestChannel(GuestSessionPolicy policy = {});

    /// Call after the byte transport is connected. A new open clears any partial
    /// frame left from the previous channel.
    core::ValidationReport open(std::uint64_t now_ms);

    /// Call when the transport cannot be opened, read or written. This becomes a
    /// distinct terminal state with reconnect advice.
    core::ValidationReport fail_connection(std::uint64_t now_ms, std::string reason);

    /// Feeds bytes read from the guest. Complete frames are decoded and applied
    /// in arrival order. A zero or oversized declared length resets the frame
    /// stream and ends the session as ConnectionFailed, because the length
    /// boundary is no longer trustworthy.
    core::ValidationReport receive(std::string_view bytes, std::uint64_t now_ms);

    /// Advances the session deadlines.
    core::ValidationReport tick(std::uint64_t now_ms);

    /// Host-initiated close.
    core::ValidationReport close(std::uint64_t now_ms, std::string reason = {});

    void reset();

    [[nodiscard]] const GuestSession& session() const;
    [[nodiscard]] GuestSession& session();

    /// Bytes buffered for an incomplete frame.
    [[nodiscard]] std::size_t buffered_bytes() const;

private:
    GuestSession session_;
    FrameDecoder decoder_;
};

} // namespace veldroid::protocol
