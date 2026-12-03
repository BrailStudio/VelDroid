#include "veldroid/protocol/control_channel.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace veldroid::protocol {
namespace {

const nlohmann::json* find_member(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    return it == object.end() ? nullptr : &(*it);
}

std::optional<std::uint64_t> read_unsigned(const nlohmann::json& value) {
    if (value.is_number_unsigned()) {
        return value.get<std::uint64_t>();
    }
    if (value.is_number_integer()) {
        const auto signed_value = value.get<std::int64_t>();
        if (signed_value >= 0) {
            return static_cast<std::uint64_t>(signed_value);
        }
    }
    return std::nullopt;
}

std::optional<std::uint64_t> read_unsigned_member(const nlohmann::json& object,
                                                  const char* key) {
    const auto* member = find_member(object, key);
    if (member == nullptr) {
        return std::nullopt;
    }
    return read_unsigned(*member);
}

bool is_non_empty_string(const nlohmann::json& value) {
    return value.is_string() && !value.get<std::string>().empty();
}

bool is_finite_number(const nlohmann::json& value) {
    return value.is_number() && std::isfinite(value.get<double>());
}

void merge_report(core::ValidationReport& target, const core::ValidationReport& source) {
    for (const auto& issue : source.issues()) {
        target.add(issue.severity, issue.code, issue.message);
    }
}

void validate_hello(const nlohmann::json& payload, core::ValidationReport& report) {
    const auto* image = find_member(payload, "image_version");
    if (image == nullptr || !is_non_empty_string(*image)) {
        report.error("protocol.hello.image_version",
                     "image_version must be a non-empty string");
    } else if (image->get<std::string>().size() > 256U) {
        report.error("protocol.hello.image_version",
                     "image_version must be at most 256 characters");
    }

    const auto api_level = read_unsigned_member(payload, "android_api_level");
    if (!api_level || *api_level == 0U || *api_level > 1000U) {
        report.error("protocol.hello.android_api_level",
                     "android_api_level must be a positive integer");
    }

    const auto* capabilities = find_member(payload, "capabilities");
    if (capabilities != nullptr) {
        if (!capabilities->is_array()) {
            report.error("protocol.hello.capabilities",
                         "capabilities must be an array of strings");
        } else if (capabilities->size() > 64U) {
            report.error("protocol.hello.capabilities",
                         "at most 64 capabilities may be advertised");
        } else {
            for (const auto& capability : *capabilities) {
                if (!is_non_empty_string(capability)) {
                    report.error("protocol.hello.capabilities",
                                 "every capability must be a non-empty string");
                    break;
                }
                if (capability.get<std::string>().size() > 64U) {
                    report.error("protocol.hello.capabilities",
                                 "each capability must be at most 64 characters");
                    break;
                }
            }
        }
    }
}

void validate_boot_state(const nlohmann::json& payload, core::ValidationReport& report) {
    const auto* stage = find_member(payload, "stage");
    if (stage == nullptr || !stage->is_string() ||
        !boot_stage_from_string(stage->get<std::string>()).has_value()) {
        report.error("protocol.boot_state.stage",
                     "stage must be one of booting, ready, shutting_down, faulted");
    }

    const auto* detail = find_member(payload, "detail");
    if (detail != nullptr &&
        (!detail->is_string() || detail->get<std::string>().size() > 512U)) {
        report.error("protocol.boot_state.detail",
                     "detail must be a string of at most 512 characters");
    }
}

void validate_health(const nlohmann::json& payload, core::ValidationReport& report) {
    const auto uptime = read_unsigned_member(payload, "uptime_seconds");
    if (!uptime) {
        report.error("protocol.health.uptime_seconds",
                     "uptime_seconds must be a non-negative integer");
    }

    const auto* cpu_load = find_member(payload, "cpu_load_percent");
    if (cpu_load != nullptr) {
        if (!is_finite_number(*cpu_load)) {
            report.error("protocol.health.cpu_load_percent",
                         "cpu_load_percent must be a finite number");
        } else {
            const double value = cpu_load->get<double>();
            if (value < 0.0 || value > 100.0) {
                report.error("protocol.health.cpu_load_percent",
                             "cpu_load_percent must be between 0 and 100");
            }
        }
    }

    const auto* memory = find_member(payload, "memory_available_bytes");
    if (memory != nullptr && !read_unsigned(*memory).has_value()) {
        report.error("protocol.health.memory_available_bytes",
                     "memory_available_bytes must be a non-negative integer");
    }
}

void validate_ack(const nlohmann::json& payload, core::ValidationReport& report) {
    if (!read_unsigned_member(payload, "request_sequence").has_value()) {
        report.error("protocol.ack.request_sequence",
                     "request_sequence must be a non-negative integer");
    }

    const auto* ok = find_member(payload, "ok");
    if (ok == nullptr || !ok->is_boolean()) {
        report.error("protocol.ack.ok", "ok must be a boolean");
        return;
    }

    const auto* error = find_member(payload, "error");
    if (!ok->get<bool>()) {
        if (error == nullptr || !is_non_empty_string(*error)) {
            report.error("protocol.ack.error",
                         "error must explain a failed request");
        } else if (error->get<std::string>().size() > 512U) {
            report.error("protocol.ack.error",
                         "error must be at most 512 characters");
        }
    } else if (error != nullptr && error->is_string() &&
               !error->get<std::string>().empty()) {
        report.warning("protocol.ack.error_ignored",
                       "error is present on a successful acknowledgement");
    }
}

std::uint32_t read_length(std::string_view buffer) {
    const auto byte_at = [buffer](std::size_t index) {
        return static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[index]));
    };
    return (byte_at(0) << 24U) | (byte_at(1) << 16U) | (byte_at(2) << 8U) |
           byte_at(3);
}

} // namespace

std::string_view to_string(MessageType type) {
    switch (type) {
    case MessageType::Hello:
        return "hello";
    case MessageType::BootState:
        return "boot_state";
    case MessageType::Health:
        return "health";
    case MessageType::Ack:
        return "ack";
    }
    return "unknown";
}

std::optional<MessageType> message_type_from_string(std::string_view value) {
    if (value == "hello") {
        return MessageType::Hello;
    }
    if (value == "boot_state") {
        return MessageType::BootState;
    }
    if (value == "health") {
        return MessageType::Health;
    }
    if (value == "ack") {
        return MessageType::Ack;
    }
    return std::nullopt;
}

std::string_view to_string(BootStage stage) {
    switch (stage) {
    case BootStage::Booting:
        return "booting";
    case BootStage::Ready:
        return "ready";
    case BootStage::ShuttingDown:
        return "shutting_down";
    case BootStage::Faulted:
        return "faulted";
    }
    return "unknown";
}

std::optional<BootStage> boot_stage_from_string(std::string_view value) {
    if (value == "booting") {
        return BootStage::Booting;
    }
    if (value == "ready") {
        return BootStage::Ready;
    }
    if (value == "shutting_down") {
        return BootStage::ShuttingDown;
    }
    if (value == "faulted") {
        return BootStage::Faulted;
    }
    return std::nullopt;
}

core::ValidationReport validate(const Envelope& envelope) {
    core::ValidationReport report;

    if (envelope.protocol_version != kProtocolVersion) {
        report.error("protocol.version",
                     "unsupported protocol version " +
                         std::to_string(envelope.protocol_version));
    }

    if (envelope.sequence == 0U) {
        report.error("protocol.envelope.sequence",
                     "sequence must start at 1 and increase");
    }

    if (!envelope.payload.is_object()) {
        report.error("protocol.payload", "payload must be a JSON object");
        return report;
    }

    switch (envelope.type) {
    case MessageType::Hello:
        validate_hello(envelope.payload, report);
        break;
    case MessageType::BootState:
        validate_boot_state(envelope.payload, report);
        break;
    case MessageType::Health:
        validate_health(envelope.payload, report);
        break;
    case MessageType::Ack:
        validate_ack(envelope.payload, report);
        break;
    }

    return report;
}

nlohmann::json to_json(const Envelope& envelope) {
    nlohmann::json value;
    value["protocol_version"] = envelope.protocol_version;
    value["type"] = std::string(to_string(envelope.type));
    value["sequence"] = envelope.sequence;
    value["payload"] = envelope.payload;
    return value;
}

std::optional<Envelope> envelope_from_json(const nlohmann::json& value,
                                           core::ValidationReport& report) {
    if (!value.is_object()) {
        report.error("protocol.envelope", "envelope must be a JSON object");
        return std::nullopt;
    }

    const auto* version = find_member(value, "protocol_version");
    std::optional<std::uint64_t> parsed_version;
    if (version != nullptr) {
        parsed_version = read_unsigned(*version);
    }
    if (!parsed_version ||
        *parsed_version >
            static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
        report.error("protocol.envelope.protocol_version",
                     "protocol_version must be a non-negative integer");
        return std::nullopt;
    }

    const auto* type = find_member(value, "type");
    if (type == nullptr || !type->is_string()) {
        report.error("protocol.envelope.type", "type must be a string");
        return std::nullopt;
    }
    const auto parsed_type = message_type_from_string(type->get<std::string>());
    if (!parsed_type) {
        report.error("protocol.envelope.type", "unknown message type");
        return std::nullopt;
    }

    const auto sequence = read_unsigned_member(value, "sequence");
    if (!sequence) {
        report.error("protocol.envelope.sequence",
                     "sequence must be a non-negative integer");
        return std::nullopt;
    }

    const auto* payload = find_member(value, "payload");
    if (payload == nullptr || !payload->is_object()) {
        report.error("protocol.envelope.payload", "payload must be a JSON object");
        return std::nullopt;
    }

    Envelope envelope;
    envelope.protocol_version = static_cast<int>(*parsed_version);
    envelope.type = *parsed_type;
    envelope.sequence = *sequence;
    envelope.payload = *payload;
    return envelope;
}

nlohmann::json make_hello(const Hello& hello) {
    nlohmann::json payload;
    payload["image_version"] = hello.image_version;
    payload["android_api_level"] = hello.android_api_level;
    if (!hello.capabilities.empty()) {
        payload["capabilities"] = hello.capabilities;
    }
    return payload;
}

nlohmann::json make_boot_state(const BootStatus& status) {
    nlohmann::json payload;
    payload["stage"] = std::string(to_string(status.stage));
    if (!status.detail.empty()) {
        payload["detail"] = status.detail;
    }
    return payload;
}

nlohmann::json make_health(const Health& health) {
    nlohmann::json payload;
    payload["uptime_seconds"] = health.uptime_seconds;
    if (health.cpu_load_percent) {
        payload["cpu_load_percent"] = *health.cpu_load_percent;
    }
    if (health.memory_available_bytes) {
        payload["memory_available_bytes"] = *health.memory_available_bytes;
    }
    return payload;
}

nlohmann::json make_ack(const Ack& ack) {
    nlohmann::json payload;
    payload["request_sequence"] = ack.request_sequence;
    payload["ok"] = ack.ok;
    if (!ack.error.empty()) {
        payload["error"] = ack.error;
    }
    return payload;
}

std::optional<Hello> parse_hello(const nlohmann::json& payload,
                                 core::ValidationReport& report) {
    core::ValidationReport payload_report;
    validate_hello(payload, payload_report);
    merge_report(report, payload_report);
    if (!payload_report.ok()) {
        return std::nullopt;
    }

    Hello hello;
    hello.image_version = payload.at("image_version").get<std::string>();
    hello.android_api_level =
        static_cast<int>(payload.at("android_api_level").get<std::uint64_t>());
    const auto* capabilities = find_member(payload, "capabilities");
    if (capabilities != nullptr) {
        hello.capabilities = capabilities->get<std::vector<std::string>>();
    }
    return hello;
}

std::optional<BootStatus> parse_boot_state(const nlohmann::json& payload,
                                           core::ValidationReport& report) {
    core::ValidationReport payload_report;
    validate_boot_state(payload, payload_report);
    merge_report(report, payload_report);
    if (!payload_report.ok()) {
        return std::nullopt;
    }

    BootStatus status;
    status.stage = *boot_stage_from_string(payload.at("stage").get<std::string>());
    const auto* detail = find_member(payload, "detail");
    if (detail != nullptr) {
        status.detail = detail->get<std::string>();
    }
    return status;
}

std::optional<Health> parse_health(const nlohmann::json& payload,
                                   core::ValidationReport& report) {
    core::ValidationReport payload_report;
    validate_health(payload, payload_report);
    merge_report(report, payload_report);
    if (!payload_report.ok()) {
        return std::nullopt;
    }

    Health health;
    health.uptime_seconds = payload.at("uptime_seconds").get<std::uint64_t>();
    const auto* cpu_load = find_member(payload, "cpu_load_percent");
    if (cpu_load != nullptr) {
        health.cpu_load_percent = cpu_load->get<double>();
    }
    const auto* memory = find_member(payload, "memory_available_bytes");
    if (memory != nullptr) {
        health.memory_available_bytes = memory->get<std::uint64_t>();
    }
    return health;
}

Envelope make_message(MessageType type, std::uint64_t sequence,
                      nlohmann::json payload) {
    Envelope envelope;
    envelope.type = type;
    envelope.sequence = sequence;
    envelope.payload = std::move(payload);
    return envelope;
}

std::optional<std::string> encode_frame(const Envelope& envelope) {
    if (!validate(envelope).ok()) {
        return std::nullopt;
    }

    std::string body;
    try {
        body = to_json(envelope).dump();
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }

    if (body.empty() || body.size() > kMaxFrameBytes) {
        return std::nullopt;
    }

    const auto length = static_cast<std::uint32_t>(body.size());
    std::string frame;
    frame.resize(kFrameHeaderBytes);
    frame[0] = static_cast<char>((length >> 24U) & 0xFFU);
    frame[1] = static_cast<char>((length >> 16U) & 0xFFU);
    frame[2] = static_cast<char>((length >> 8U) & 0xFFU);
    frame[3] = static_cast<char>(length & 0xFFU);
    frame.append(body);
    return frame;
}

void FrameDecoder::append(std::string_view chunk) {
    if (chunk.empty()) {
        return;
    }
    buffer_.append(chunk.data(), chunk.size());
}

std::vector<Envelope> FrameDecoder::drain(core::ValidationReport& report) {
    std::vector<Envelope> messages;

    while (buffer_.size() >= kFrameHeaderBytes) {
        const auto length = read_length(buffer_);

        if (length == 0U) {
            report.error("protocol.frame.empty", "frame declares a zero-length body");
            buffer_.clear();
            break;
        }
        if (length > kMaxFrameBytes) {
            report.error("protocol.frame.too_large",
                         "frame declares " + std::to_string(length) +
                             " bytes, above the " +
                             std::to_string(kMaxFrameBytes) + " byte limit");
            buffer_.clear();
            break;
        }

        const auto frame_size = kFrameHeaderBytes + static_cast<std::size_t>(length);
        if (buffer_.size() < frame_size) {
            break;
        }

        const std::string body(buffer_.data() + kFrameHeaderBytes,
                               static_cast<std::size_t>(length));
        buffer_.erase(0, frame_size);

        const auto parsed = nlohmann::json::parse(body, nullptr, false);
        if (parsed.is_discarded()) {
            report.error("protocol.frame.json", "frame body is not valid JSON");
            continue;
        }

        core::ValidationReport frame_report;
        try {
            auto envelope = envelope_from_json(parsed, frame_report);
            if (envelope) {
                merge_report(frame_report, validate(*envelope));
            }
            merge_report(report, frame_report);
            if (envelope && frame_report.ok()) {
                messages.push_back(std::move(*envelope));
            }
        } catch (const nlohmann::json::exception& error) {
            report.error("protocol.frame.json",
                         std::string("frame could not be decoded: ") + error.what());
        }
    }

    return messages;
}

std::size_t FrameDecoder::buffered_bytes() const {
    return buffer_.size();
}

void FrameDecoder::reset() {
    buffer_.clear();
}

} // namespace veldroid::protocol
