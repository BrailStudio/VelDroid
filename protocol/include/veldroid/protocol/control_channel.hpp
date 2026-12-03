#pragma once

#include "veldroid/core/validation.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace veldroid::protocol {

/// Wire protocol between the VelDroid host service and the Android guest agent.
/// One version covers the whole channel: there are no per-message version
/// numbers to disagree with each other.
inline constexpr int kProtocolVersion = 1;

/// A frame is a 4-byte big-endian length followed by UTF-8 JSON. The cap keeps a
/// compromised or buggy guest from forcing the host to buffer without limit.
inline constexpr std::size_t kMaxFrameBytes = 64U * 1024U;
inline constexpr std::size_t kFrameHeaderBytes = 4U;

enum class MessageType {
    Hello,
    BootState,
    Health,
    Ack,
};

[[nodiscard]] std::string_view to_string(MessageType type);
[[nodiscard]] std::optional<MessageType> message_type_from_string(std::string_view value);

enum class BootStage {
    Booting,
    Ready,
    ShuttingDown,
    Faulted,
};

[[nodiscard]] std::string_view to_string(BootStage stage);
[[nodiscard]] std::optional<BootStage> boot_stage_from_string(std::string_view value);

/// The common envelope. Payloads are typed by `type` and validated separately.
struct Envelope {
    int protocol_version = kProtocolVersion;
    MessageType type = MessageType::Hello;
    std::uint64_t sequence = 0;
    nlohmann::json payload = nlohmann::json::object();
};

/// Checks the envelope and its payload. Never throws on malformed JSON: callers
/// pass untrusted guest data through here.
[[nodiscard]] core::ValidationReport validate(const Envelope& envelope);

[[nodiscard]] nlohmann::json to_json(const Envelope& envelope);

/// Parses the envelope structure. Returns nullopt only for structural failures
/// (missing fields, wrong JSON types, unknown message type). Semantic problems
/// such as an unsupported version are reported by `validate`.
[[nodiscard]] std::optional<Envelope> envelope_from_json(const nlohmann::json& value,
                                                         core::ValidationReport& report);

struct Hello {
    std::string image_version;
    int android_api_level = 0;
    std::vector<std::string> capabilities;
};

struct BootStatus {
    BootStage stage = BootStage::Booting;
    std::string detail;
};

struct Health {
    std::optional<double> cpu_load_percent;
    std::optional<std::uint64_t> memory_available_bytes;
    std::uint64_t uptime_seconds = 0;
};

struct Ack {
    std::uint64_t request_sequence = 0;
    bool ok = true;
    std::string error;
};

[[nodiscard]] nlohmann::json make_hello(const Hello& hello);
[[nodiscard]] nlohmann::json make_boot_state(const BootStatus& status);
[[nodiscard]] nlohmann::json make_health(const Health& health);
[[nodiscard]] nlohmann::json make_ack(const Ack& ack);

/// Typed extraction for already-validated payloads. Each function validates
/// again, so calling one directly on untrusted JSON is safe; it returns nullopt
/// and records issues when the payload is invalid.
[[nodiscard]] std::optional<Hello> parse_hello(const nlohmann::json& payload,
                                               core::ValidationReport& report);
[[nodiscard]] std::optional<BootStatus> parse_boot_state(const nlohmann::json& payload,
                                                         core::ValidationReport& report);
[[nodiscard]] std::optional<Health> parse_health(const nlohmann::json& payload,
                                                 core::ValidationReport& report);

[[nodiscard]] Envelope make_message(MessageType type, std::uint64_t sequence,
                                    nlohmann::json payload);

/// Validates, serialises and frames a message. Returns nullopt when the
/// envelope is invalid or its JSON would exceed the frame cap.
[[nodiscard]] std::optional<std::string> encode_frame(const Envelope& envelope);

/// Incremental decoder for a byte stream. Frames may arrive split or coalesced.
/// Invalid frames are reported and skipped; the decoder keeps decoding the next
/// frame because the length prefix still gives a trustworthy boundary.
class FrameDecoder {
public:
    void append(std::string_view chunk);

    /// Returns every complete, structurally and semantically valid message.
    /// Problems are appended to `report`.
    [[nodiscard]] std::vector<Envelope> drain(core::ValidationReport& report);

    [[nodiscard]] std::size_t buffered_bytes() const;
    void reset();

private:
    std::string buffer_;
};

} // namespace veldroid::protocol
