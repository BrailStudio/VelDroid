#include "veldroid/protocol/control_channel.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace protocol = veldroid::protocol;

namespace {

using veldroid::core::ValidationReport;
using veldroid::protocol::BootStage;
using veldroid::protocol::BootStatus;
using veldroid::protocol::Envelope;
using veldroid::protocol::FrameDecoder;
using veldroid::protocol::MessageType;

bool has_code(const ValidationReport& report, std::string_view code) {
    for (const auto& issue : report.issues()) {
        if (issue.code == std::string(code)) {
            return true;
        }
    }
    return false;
}

protocol::Envelope message(MessageType type, nlohmann::json payload,
                           std::uint64_t sequence = 1) {
    return protocol::make_message(type, sequence, std::move(payload));
}

protocol::Hello good_hello() {
    protocol::Hello hello;
    hello.image_version = "aosp_x86_64-15.0.0_r1";
    hello.android_api_level = 35;
    hello.capabilities = {"input", "clipboard"};
    return hello;
}

Envelope good_hello_envelope(std::uint64_t sequence = 7) {
    return message(MessageType::Hello, protocol::make_hello(good_hello()), sequence);
}

Envelope good_boot_envelope(BootStage stage = BootStage::Ready) {
    BootStatus status;
    status.stage = stage;
    status.detail = "boot completed";
    return message(MessageType::BootState, protocol::make_boot_state(status));
}

Envelope good_health_envelope() {
    protocol::Health health;
    health.cpu_load_percent = 12.5;
    health.memory_available_bytes = 512ULL * 1024ULL * 1024ULL;
    health.uptime_seconds = 42;
    return message(MessageType::Health, protocol::make_health(health));
}

Envelope good_ack_envelope() {
    protocol::Ack ack;
    ack.request_sequence = 3;
    ack.ok = true;
    return message(MessageType::Ack, protocol::make_ack(ack));
}

std::string raw_header(std::uint32_t length) {
    std::string header(4, '\0');
    header[0] = static_cast<char>((length >> 24U) & 0xFFU);
    header[1] = static_cast<char>((length >> 16U) & 0xFFU);
    header[2] = static_cast<char>((length >> 8U) & 0xFFU);
    header[3] = static_cast<char>(length & 0xFFU);
    return header;
}

std::string raw_frame(std::string_view body) {
    std::string frame = raw_header(static_cast<std::uint32_t>(body.size()));
    if (!body.empty()) {
        frame.append(body.data(), body.size());
    }
    return frame;
}

std::vector<Envelope> decode(std::string_view bytes, ValidationReport& report) {
    FrameDecoder decoder;
    decoder.append(bytes);
    return decoder.drain(report);
}

} // namespace

TEST(ControlChannel, MessageTypeNamesRoundTrip) {
    for (const auto type : {MessageType::Hello, MessageType::BootState,
                            MessageType::Health, MessageType::Ack}) {
        const auto parsed = protocol::message_type_from_string(protocol::to_string(type));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(*parsed, type);
    }
}

TEST(ControlChannel, BootStageNamesRoundTrip) {
    for (const auto stage : {BootStage::Booting, BootStage::Ready,
                             BootStage::ShuttingDown, BootStage::Faulted}) {
        const auto parsed = protocol::boot_stage_from_string(protocol::to_string(stage));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(*parsed, stage);
    }
}

TEST(ControlChannel, UnknownNamesAreRejected) {
    EXPECT_FALSE(protocol::message_type_from_string("exec").has_value());
    EXPECT_FALSE(protocol::message_type_from_string("HELLO").has_value());
    EXPECT_FALSE(protocol::boot_stage_from_string("sleeping").has_value());
}

TEST(ControlChannel, HelloIsValid) {
    const auto report = protocol::validate(good_hello_envelope());
    EXPECT_TRUE(report.ok());
}

TEST(ControlChannel, HelloRejectsEmptyImageVersion) {
    auto hello = good_hello();
    hello.image_version.clear();
    const auto report = protocol::validate(
        message(MessageType::Hello, protocol::make_hello(hello)));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.hello.image_version"));
}

TEST(ControlChannel, HelloRejectsLongImageVersion) {
    auto hello = good_hello();
    hello.image_version = std::string(257, 'x');
    const auto report = protocol::validate(
        message(MessageType::Hello, protocol::make_hello(hello)));
    EXPECT_FALSE(report.ok());
}

TEST(ControlChannel, HelloRejectsZeroApiLevel) {
    auto hello = good_hello();
    hello.android_api_level = 0;
    const auto report = protocol::validate(
        message(MessageType::Hello, protocol::make_hello(hello)));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.hello.android_api_level"));
}

TEST(ControlChannel, HelloRejectsMoreThanSixtyFourCapabilities) {
    auto hello = good_hello();
    hello.capabilities.assign(65, std::string("cap"));
    const auto report = protocol::validate(
        message(MessageType::Hello, protocol::make_hello(hello)));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.hello.capabilities"));
}

TEST(ControlChannel, HelloRejectsNonStringCapability) {
    nlohmann::json payload = {
        {"image_version", "image"},
        {"android_api_level", 35},
        {"capabilities", {"input", 7}},
    };
    const auto report = protocol::validate(message(MessageType::Hello, payload));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.hello.capabilities"));
}

TEST(ControlChannel, BootStateCoversEveryStage) {
    for (const auto stage : {BootStage::Booting, BootStage::Ready,
                             BootStage::ShuttingDown, BootStage::Faulted}) {
        const auto report = protocol::validate(good_boot_envelope(stage));
        EXPECT_TRUE(report.ok()) << protocol::to_string(stage);
    }
}

TEST(ControlChannel, BootStateRejectsUnknownStage) {
    nlohmann::json payload = {{"stage", "sleeping"}};
    const auto report = protocol::validate(message(MessageType::BootState, payload));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.boot_state.stage"));
}

TEST(ControlChannel, BootStateRejectsLongDetail) {
    nlohmann::json payload = {
        {"stage", "ready"},
        {"detail", std::string(513, 'd')},
    };
    const auto report = protocol::validate(message(MessageType::BootState, payload));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.boot_state.detail"));
}

TEST(ControlChannel, HealthIsValid) {
    const auto report = protocol::validate(good_health_envelope());
    EXPECT_TRUE(report.ok());
}

TEST(ControlChannel, HealthRejectsCpuAboveOneHundred) {
    nlohmann::json payload = {
        {"uptime_seconds", 1},
        {"cpu_load_percent", 100.5},
    };
    const auto report = protocol::validate(message(MessageType::Health, payload));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.health.cpu_load_percent"));
}

TEST(ControlChannel, HealthRejectsNegativeCpu) {
    nlohmann::json payload = {
        {"uptime_seconds", 1},
        {"cpu_load_percent", -0.1},
    };
    const auto report = protocol::validate(message(MessageType::Health, payload));
    EXPECT_FALSE(report.ok());
}

TEST(ControlChannel, HealthRejectsNonNumericCpu) {
    nlohmann::json payload = {
        {"uptime_seconds", 1},
        {"cpu_load_percent", "busy"},
    };
    const auto report = protocol::validate(message(MessageType::Health, payload));
    EXPECT_FALSE(report.ok());
}

TEST(ControlChannel, HealthRejectsNegativeUptime) {
    nlohmann::json payload = {
        {"uptime_seconds", -1},
    };
    const auto report = protocol::validate(message(MessageType::Health, payload));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.health.uptime_seconds"));
}

TEST(ControlChannel, HealthRejectsNegativeMemory) {
    nlohmann::json payload = {
        {"uptime_seconds", 1},
        {"memory_available_bytes", -1},
    };
    const auto report = protocol::validate(message(MessageType::Health, payload));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.health.memory_available_bytes"));
}

TEST(ControlChannel, AckSucceedsWithoutError) {
    const auto report = protocol::validate(good_ack_envelope());
    EXPECT_TRUE(report.ok());
    EXPECT_FALSE(report.has_warnings());
}

TEST(ControlChannel, AckFailureRequiresError) {
    protocol::Ack ack;
    ack.request_sequence = 9;
    ack.ok = false;
    const auto report = protocol::validate(
        message(MessageType::Ack, protocol::make_ack(ack)));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.ack.error"));
}

TEST(ControlChannel, AckFailureWithErrorIsValid) {
    protocol::Ack ack;
    ack.request_sequence = 9;
    ack.ok = false;
    ack.error = "no such instance";
    const auto report = protocol::validate(
        message(MessageType::Ack, protocol::make_ack(ack)));
    EXPECT_TRUE(report.ok());
}

TEST(ControlChannel, AckSuccessWithErrorWarns) {
    protocol::Ack ack;
    ack.request_sequence = 9;
    ack.ok = true;
    ack.error = "ignored";
    const auto report = protocol::validate(
        message(MessageType::Ack, protocol::make_ack(ack)));
    EXPECT_TRUE(report.ok());
    EXPECT_TRUE(report.has_warnings());
    EXPECT_TRUE(has_code(report, "protocol.ack.error_ignored"));
}

TEST(ControlChannel, AckRequiresBooleanOk) {
    nlohmann::json payload = {
        {"request_sequence", 1},
        {"ok", "yes"},
    };
    const auto report = protocol::validate(message(MessageType::Ack, payload));
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.ack.ok"));
}

TEST(ControlChannel, EnvelopeJsonRoundTrips) {
    const auto original = good_hello_envelope(1234);
    const auto json = protocol::to_json(original);

    ValidationReport report;
    const auto parsed = protocol::envelope_from_json(json, report);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(parsed->protocol_version, protocol::kProtocolVersion);
    EXPECT_EQ(parsed->type, MessageType::Hello);
    EXPECT_EQ(parsed->sequence, 1234U);
    EXPECT_EQ(parsed->payload.at("image_version").get<std::string>(),
              "aosp_x86_64-15.0.0_r1");
    EXPECT_TRUE(protocol::validate(*parsed).ok());
}

TEST(ControlChannel, EnvelopeRoundTripsLargeSequence) {
    const auto original = good_ack_envelope();
    auto copy = original;
    copy.sequence = std::numeric_limits<std::uint64_t>::max();

    ValidationReport report;
    const auto parsed = protocol::envelope_from_json(protocol::to_json(copy), report);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(parsed->sequence, std::numeric_limits<std::uint64_t>::max());
}

TEST(ControlChannel, EnvelopeRejectsUnknownType) {
    auto json = protocol::to_json(good_hello_envelope());
    json["type"] = "exec";

    ValidationReport report;
    const auto parsed = protocol::envelope_from_json(json, report);
    EXPECT_FALSE(parsed.has_value());
    EXPECT_FALSE(report.ok());
    EXPECT_TRUE(has_code(report, "protocol.envelope.type"));
}

TEST(ControlChannel, EnvelopeRejectsMissingSequence) {
    auto json = protocol::to_json(good_hello_envelope());
    json.erase("sequence");

    ValidationReport report;
    EXPECT_FALSE(protocol::envelope_from_json(json, report).has_value());
    EXPECT_TRUE(has_code(report, "protocol.envelope.sequence"));
}

TEST(ControlChannel, EnvelopeRejectsNonObjectPayload) {
    auto json = protocol::to_json(good_hello_envelope());
    json["payload"] = "not an object";

    ValidationReport report;
    EXPECT_FALSE(protocol::envelope_from_json(json, report).has_value());
    EXPECT_TRUE(has_code(report, "protocol.envelope.payload"));
}

TEST(ControlChannel, EnvelopeRejectsNonObjectRoot) {
    ValidationReport report;
    EXPECT_FALSE(protocol::envelope_from_json(nlohmann::json::array(), report)
                     .has_value());
    EXPECT_TRUE(has_code(report, "protocol.envelope"));
}

TEST(ControlChannel, UnsupportedVersionIsReported) {
    auto json = protocol::to_json(good_boot_envelope());
    json["protocol_version"] = 2;

    ValidationReport report;
    const auto parsed = protocol::envelope_from_json(json, report);
    ASSERT_TRUE(parsed.has_value());
    const auto semantic = protocol::validate(*parsed);
    EXPECT_FALSE(semantic.ok());
    EXPECT_TRUE(has_code(semantic, "protocol.version"));
}

TEST(ControlChannel, EncodeDecodeSingleFrame) {
    const auto frame = protocol::encode_frame(good_hello_envelope(42));
    ASSERT_TRUE(frame.has_value());

    ValidationReport report;
    const auto messages = decode(*frame, report);
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(messages[0].type, MessageType::Hello);
    EXPECT_EQ(messages[0].sequence, 42U);
    EXPECT_EQ(messages[0].payload.at("android_api_level").get<int>(), 35);
}

TEST(ControlChannel, FrameHeaderUsesBigEndianLength) {
    const auto frame = protocol::encode_frame(good_boot_envelope());
    ASSERT_TRUE(frame.has_value());
    ASSERT_GE(frame->size(), 4U);

    const auto body_size = static_cast<std::uint32_t>(frame->size() - 4U);
    const auto byte_at = [&frame](std::size_t index) {
        return static_cast<std::uint32_t>(
            static_cast<unsigned char>((*frame)[index]));
    };
    const auto declared = (byte_at(0) << 24U) | (byte_at(1) << 16U) |
                          (byte_at(2) << 8U) | byte_at(3);
    EXPECT_EQ(declared, body_size);
}

TEST(ControlChannel, EncodeRejectsInvalidEnvelope) {
    auto hello = good_hello();
    hello.android_api_level = 0;
    EXPECT_FALSE(protocol::encode_frame(
                     message(MessageType::Hello, protocol::make_hello(hello)))
                     .has_value());
}

TEST(ControlChannel, DecoderWaitsForTheWholeBody) {
    const auto frame = protocol::encode_frame(good_hello_envelope());
    ASSERT_TRUE(frame.has_value());
    const auto partial = frame->substr(0, frame->size() - 1);

    FrameDecoder decoder;
    decoder.append(partial);
    ValidationReport report;
    EXPECT_TRUE(decoder.drain(report).empty());
    EXPECT_EQ(decoder.buffered_bytes(), partial.size());

    decoder.append(frame->substr(frame->size() - 1));
    const auto messages = decoder.drain(report);
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_TRUE(report.ok());
}

TEST(ControlChannel, DecoderReassemblesASplitHeader) {
    const auto frame = protocol::encode_frame(good_health_envelope());
    ASSERT_TRUE(frame.has_value());

    FrameDecoder decoder;
    decoder.append(std::string_view(*frame).substr(0, 2));
    ValidationReport report;
    EXPECT_TRUE(decoder.drain(report).empty());

    decoder.append(std::string_view(*frame).substr(2));
    const auto messages = decoder.drain(report);
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].type, MessageType::Health);
}

TEST(ControlChannel, DecoderHandlesCoalescedFrames) {
    const auto first = protocol::encode_frame(good_hello_envelope(1));
    const auto second = protocol::encode_frame(good_ack_envelope());
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());

    ValidationReport report;
    const auto messages = decode(*first + *second, report);
    ASSERT_EQ(messages.size(), 2U);
    EXPECT_TRUE(report.ok());
    EXPECT_EQ(messages[0].sequence, 1U);
    EXPECT_EQ(messages[1].type, MessageType::Ack);
}

TEST(ControlChannel, DecoderRejectsZeroLengthFrame) {
    FrameDecoder decoder;
    decoder.append(raw_header(0));
    ValidationReport report;
    EXPECT_TRUE(decoder.drain(report).empty());
    EXPECT_TRUE(has_code(report, "protocol.frame.empty"));
    EXPECT_EQ(decoder.buffered_bytes(), 0U);
}

TEST(ControlChannel, DecoderRejectsOversizedFrame) {
    FrameDecoder decoder;
    decoder.append(
        raw_header(static_cast<std::uint32_t>(protocol::kMaxFrameBytes + 1U)));
    ValidationReport report;
    EXPECT_TRUE(decoder.drain(report).empty());
    EXPECT_TRUE(has_code(report, "protocol.frame.too_large"));
    EXPECT_EQ(decoder.buffered_bytes(), 0U);
}

TEST(ControlChannel, DecoderSkipsMalformedJsonAndKeepsGoing) {
    const auto good = protocol::encode_frame(good_boot_envelope());
    ASSERT_TRUE(good.has_value());

    ValidationReport report;
    const auto messages = decode(raw_frame("{not json") + *good, report);
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_TRUE(has_code(report, "protocol.frame.json"));
}

TEST(ControlChannel, DecoderDropsUnsupportedVersion) {
    auto envelope = good_boot_envelope();
    envelope.protocol_version = 2;
    nlohmann::json json = protocol::to_json(envelope);

    ValidationReport report;
    const auto messages = decode(raw_frame(json.dump()), report);
    EXPECT_TRUE(messages.empty());
    EXPECT_TRUE(has_code(report, "protocol.version"));
}

TEST(ControlChannel, DecoderDropsUnknownMessageType) {
    nlohmann::json json = protocol::to_json(good_boot_envelope());
    json["type"] = "exec";

    ValidationReport report;
    const auto messages = decode(raw_frame(json.dump()), report);
    EXPECT_TRUE(messages.empty());
    EXPECT_TRUE(has_code(report, "protocol.envelope.type"));
}

TEST(ControlChannel, ResetClearsBufferedBytes) {
    FrameDecoder decoder;
    decoder.append(std::string_view("\x00\x00", 2));
    EXPECT_EQ(decoder.buffered_bytes(), 2U);

    decoder.reset();
    EXPECT_EQ(decoder.buffered_bytes(), 0U);

    ValidationReport report;
    EXPECT_TRUE(decoder.drain(report).empty());
    EXPECT_TRUE(report.ok());
}
