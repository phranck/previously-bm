/**
 * @file websocket_frame_test.cpp
 * @brief Tests the frames of a WebSocket (`websocket_frame.hpp`): a browser's frames read and unmasked, each frame refused and the code it closes with, and the server's frames written.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/websocket_frame.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

using prvsly::http::FrameResult;
using prvsly::http::FrameState;
using prvsly::http::kCloseGoingAway;
using prvsly::http::kCloseInvalidData;
using prvsly::http::kCloseNormal;
using prvsly::http::kCloseProtocolError;
using prvsly::http::kCloseTooBig;
using prvsly::http::kWebSocketBinaryBytesMax;
using prvsly::http::kWebSocketControlBytesMax;
using prvsly::http::kWebSocketTextBytesMax;
using prvsly::http::ReadClientFrame;
using prvsly::http::WebSocketOpcode;
using prvsly::http::WriteCloseFrame;
using prvsly::http::WriteServerFrame;
using prvsly::test::Check;

constexpr const char *kName = "websocket frame";

/// The bit of a frame's first byte that says it is a message's last piece.
constexpr unsigned kFin = 0x80U;
/// The first reserved bit of the first byte.
constexpr unsigned kRsv1 = 0x40U;
/// The bit of the second byte that says the payload is masked.
constexpr unsigned kMask = 0x80U;
/// The length byte that says two bytes of length follow.
constexpr unsigned kLength16 = 126U;
/// The length byte that says eight bytes of length follow.
constexpr unsigned kLength64 = 127U;
/// The mask the tests' frames are masked with: RFC 6455 section 5.7's example.
constexpr std::array<unsigned char, 4> kMaskKey{0x37, 0xfa, 0x21, 0x3d};

/// How a test frame writes its length.
enum class Length : std::uint8_t {
  kShortest,  ///< In as few bytes as it needs; the default.
  kTwo,       ///< In two bytes after `kLength16`, whatever it is.
  kEight,     ///< In eight bytes after `kLength64`, whatever it is.
};

/** @brief What a test frame of a browser holds. */
struct Client {
  unsigned first = kFin | static_cast<unsigned>(WebSocketOpcode::kText);  ///< The first byte; the last piece of a text message by default.
  std::string payload;                                                    ///< The payload before masking; none by default.
  bool masked = true;                                                     ///< Whether it is masked; `true` by default.
  Length length = Length::kShortest;                                      ///< How the length is written; the shortest way by default.
  std::uint64_t named = 0;                                                ///< A length to name in place of the payload's; `0` names the payload's, the default.
};

/**
 * @brief The bytes of a browser's frame.
 * @param frame What it holds.
 * @return Its head and its masked payload.
 */
std::string Bytes(const Client &frame) {
  std::string bytes(1, static_cast<char>(frame.first));
  const std::uint64_t size = frame.named == 0 ? frame.payload.size() : frame.named;
  const unsigned mask = frame.masked ? kMask : 0U;
  if (frame.length == Length::kShortest && size < kLength16) {
    bytes += static_cast<char>(mask | static_cast<unsigned>(size));
  } else if (frame.length != Length::kEight && size <= 0xFFFFU) {
    bytes += static_cast<char>(mask | kLength16);
    bytes += static_cast<char>(size >> 8U);
    bytes += static_cast<char>(size & 0xFFU);
  } else {
    bytes += static_cast<char>(mask | kLength64);
    for (int shift = 56; shift >= 0; shift -= 8) {
      bytes += static_cast<char>((size >> static_cast<unsigned>(shift)) & 0xFFU);
    }
  }
  if (frame.masked) {
    for (const unsigned char key : kMaskKey) {
      bytes += static_cast<char>(key);
    }
  }
  for (std::size_t index = 0; index < frame.payload.size(); ++index) {
    const auto byte = static_cast<unsigned char>(frame.payload[index]);
    bytes += static_cast<char>(frame.masked ? byte ^ kMaskKey.at(index % kMaskKey.size()) : byte);
  }
  return bytes;
}

/// Room for the largest payload the server takes.
using Payload = std::array<char, kWebSocketBinaryBytesMax>;

/**
 * @brief Reads a browser's frame.
 * @param frame What it holds.
 * @param payload Where its payload goes.
 * @return What `ReadClientFrame()` found.
 */
FrameResult Read(const Client &frame, Payload &payload) { return ReadClientFrame(Bytes(frame), payload); }

/**
 * @brief The code a frame is refused with.
 * @param frame What it holds.
 * @return The close code if it is refused, `0` if it is not.
 */
std::uint16_t RefusedWith(const Client &frame) {
  Payload payload{};
  const FrameResult result = Read(frame, payload);
  return result.state == FrameState::kRefused ? result.close_code : 0;
}

void TestRead() {
  Payload payload{};
  const Client hello{.payload = "Hello"};
  const FrameResult text = Read(hello, payload);
  Check(text.state == FrameState::kComplete && text.opcode == WebSocketOpcode::kText, kName, "a masked text frame is whole");
  Check(text.length == 11 && std::string_view(payload.data(), text.payload_bytes) == "Hello", kName, "its payload is unmasked and its bytes counted");
  const std::string bytes = Bytes(hello) + Bytes({.payload = "next"});
  Check(ReadClientFrame(bytes, payload).length == 11, kName, "a frame followed by the next is read alone");
  for (std::size_t size = 0; size < 11; ++size) {
    if (ReadClientFrame(std::string_view(bytes).substr(0, size), payload).state != FrameState::kIncomplete) {
      Check(false, kName, "every part of a frame is incomplete");
    }
  }
  const std::string keys(300, 'k');
  const FrameResult binary = Read({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kBinary), .payload = keys}, payload);
  Check(binary.state == FrameState::kComplete && binary.payload_bytes == 300 && binary.length == 2 + 2 + 4 + 300, kName,
        "a binary frame with a length in two bytes is whole");
  const std::string most(kWebSocketBinaryBytesMax, 'b');
  Check(Read({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kBinary), .payload = most}, payload).state == FrameState::kComplete, kName,
        "a binary frame of the most bytes is whole");
  const FrameResult empty = Read({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kPing)}, payload);
  Check(empty.state == FrameState::kComplete && empty.opcode == WebSocketOpcode::kPing && empty.payload_bytes == 0, kName, "an empty ping is whole");
  const FrameResult close = Read({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kClose), .payload = std::string{"\x03\xe8"} + "bye"}, payload);
  Check(close.state == FrameState::kComplete && close.close_code == kCloseNormal, kName, "a close frame gives the code the browser sent");
  const FrameResult bare = Read({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kClose)}, payload);
  Check(bare.state == FrameState::kComplete && bare.close_code == 0, kName, "a close frame without a code gives none");
  const std::string umlaut = "gr\xc3\xbc\xc3\x9f";
  Check(Read({.payload = umlaut}, payload).state == FrameState::kComplete, kName, "a text frame of UTF-8 past ASCII is whole");
}

void TestRefused() {
  Check(RefusedWith({.payload = "x", .masked = false}) == kCloseProtocolError, kName, "an unmasked frame breaks the protocol");
  Check(RefusedWith({.first = static_cast<unsigned>(WebSocketOpcode::kText), .payload = "x"}) == kCloseProtocolError, kName,
        "the first piece of a message breaks it");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kContinuation), .payload = "x"}) == kCloseProtocolError, kName,
        "a continuation breaks it");
  Check(RefusedWith({.first = kFin | kRsv1 | static_cast<unsigned>(WebSocketOpcode::kText), .payload = "x"}) == kCloseProtocolError, kName,
        "a reserved bit breaks it");
  Check(RefusedWith({.first = kFin | 0x3U, .payload = "x"}) == kCloseProtocolError, kName, "an opcode RFC 6455 does not define breaks it");
  Check(RefusedWith({.first = kFin | 0xBU}) == kCloseProtocolError, kName, "so does a control opcode it does not define");
  Check(RefusedWith({.payload = "x", .length = Length::kTwo}) == kCloseProtocolError, kName, "a short length written in two bytes breaks it");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kBinary), .payload = std::string(300, 'b'), .length = Length::kEight}) ==
            kCloseProtocolError,
        kName, "a length that fits two bytes written in eight breaks it");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kBinary), .length = Length::kEight, .named = 0x8000000000000000ULL}) ==
            kCloseProtocolError,
        kName, "a length with its highest bit set breaks it");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kPing), .payload = std::string(kWebSocketControlBytesMax + 1, 'p')}) ==
            kCloseProtocolError,
        kName, "a control frame past its most bytes breaks it");
  Check(RefusedWith({.first = static_cast<unsigned>(WebSocketOpcode::kPing)}) == kCloseProtocolError, kName, "a control frame in pieces breaks it");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kClose), .payload = "\x03"}) == kCloseProtocolError, kName,
        "a close frame of one byte breaks it");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kClose), .payload = "\x03\xed"}) == kCloseProtocolError, kName,
        "a close frame with a code no frame may carry, 1005, breaks it");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kClose), .payload = std::string{"\x03\xe8"} + "\xff"}) == kCloseInvalidData,
        kName, "a close frame whose reason is not UTF-8 is invalid data");
  Check(RefusedWith({.payload = std::string(kWebSocketTextBytesMax + 1, 't')}) == kCloseTooBig, kName, "a text frame past its most bytes is too big");
  Check(RefusedWith({.payload = std::string(kWebSocketTextBytesMax, 't')}) == 0, kName, "one of the most bytes is not");
  Check(RefusedWith({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kBinary), .payload = std::string(kWebSocketBinaryBytesMax + 1, 'b')}) ==
            kCloseTooBig,
        kName, "a binary frame past its most bytes is too big");
  Check(RefusedWith({.payload = "\xc3"}) == kCloseInvalidData, kName, "a text frame that is not UTF-8 is invalid data");
  Payload payload{};
  // Two bytes, and the eight a length past 65535 takes, before the mask.
  const std::string head = Bytes({.first = kFin | static_cast<unsigned>(WebSocketOpcode::kBinary), .named = 1U << 20U}).substr(0, 10);
  const FrameResult early = ReadClientFrame(head, payload);
  Check(early.state == FrameState::kRefused && early.close_code == kCloseTooBig, kName, "a frame too big is refused once its head names the length");
  std::array<char, 4> small{};
  Check(ReadClientFrame(Bytes({.payload = "Hello"}), small).close_code == kCloseTooBig, kName, "a payload larger than the caller's room is too big");
}

void TestWrite() {
  std::array<char, 512> out{};
  const std::size_t hello = WriteServerFrame(WebSocketOpcode::kText, std::string_view("Hello"), out);
  Check(std::string_view(out.data(), hello) == "\x81\x05Hello", kName, "a short text frame is RFC 6455's example of one not masked");
  const std::string keys(300, 'k');
  const std::size_t binary = WriteServerFrame(WebSocketOpcode::kBinary, keys, out);
  Check(binary == 304 && std::string_view(out.data(), 4) == "\x82\x7e\x01\x2c", kName, "a longer binary frame names its length in two bytes");
  std::array<char, 6> tight{};
  Check(WriteServerFrame(WebSocketOpcode::kText, std::string_view("Hello"), tight) == 0, kName, "a frame that does not fit is not written");
  const std::string long_ping(kWebSocketControlBytesMax + 1, 'p');
  Check(WriteServerFrame(WebSocketOpcode::kPong, long_ping, out) == 0, kName, "a control frame past its most bytes is not written");
  const std::size_t close = WriteCloseFrame(kCloseGoingAway, out);
  Check(std::string_view(out.data(), close) == "\x88\x02\x03\xe9", kName, "a close frame carries its code");
  const std::size_t bare = WriteCloseFrame(0, out);
  Check(std::string_view(out.data(), bare) == std::string_view("\x88\x00", 2), kName, "a close frame without a code is empty");
}

}  // namespace

int main() {
  TestRead();
  TestRefused();
  TestWrite();
  return prvsly::test::Finish();
}
