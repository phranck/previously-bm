/**
 * @file websocket_frame.cpp
 * @brief The frames of a WebSocket: see `websocket_frame.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/websocket_frame.hpp"

#include "core/text/utf8.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace prvsly::http {

namespace {

constexpr unsigned kFinBit = 0x80U;           ///< The bit of the first byte that says the frame is a message's last piece.
constexpr unsigned kReservedBits = 0x70U;     ///< The three bits of the first byte an extension would use, which the server agrees to none of.
constexpr unsigned kOpcodeBits = 0x0FU;       ///< The four bits of the first byte that hold the opcode.
constexpr unsigned kControlBit = 0x08U;       ///< The opcode bit every control frame has.
constexpr unsigned kMaskBit = 0x80U;          ///< The bit of the second byte that says the payload is masked.
constexpr unsigned kLengthBits = 0x7FU;       ///< The seven bits of the second byte that hold or announce the length.
constexpr unsigned kLength16Marker = 126U;    ///< The length bits that say the length follows in two bytes.
constexpr unsigned kLength64Marker = 127U;    ///< The length bits that say the length follows in eight bytes.
constexpr std::size_t kBaseHeadBytes = 2;     ///< The two bytes every frame starts with.
constexpr std::size_t kLength16Bytes = 2;     ///< The bytes of a length after `kLength16Marker`.
constexpr std::size_t kLength64Bytes = 8;     ///< The bytes of a length after `kLength64Marker`.
constexpr std::size_t kMaskKeyBytes = 4;      ///< The bytes of the mask a browser's frame carries.
constexpr std::size_t kCloseCodeBytes = 2;    ///< The bytes of the code a close frame starts with.
constexpr unsigned kByteBits = 8U;            ///< The bits of a byte, by which a length is shifted.
constexpr unsigned kByteMask = 0xFFU;         ///< The bits of one byte.
constexpr std::uint64_t kLength16Max = 0xFFFFU;  ///< The longest length two bytes hold: `65535`.
constexpr std::uint64_t kLength64HighBit = std::uint64_t{1} << 63U;  ///< The bit of an eight-byte length RFC 6455 has be `0`.

// The codes a close frame may carry, RFC 6455 section 7.4 and the IANA registry it opens.
constexpr std::uint16_t kCloseSentFirst = 1000;      ///< The first of the codes defined for frames: `kCloseNormal`.
constexpr std::uint16_t kCloseSentLast = 1003;       ///< The last before 1004, which is reserved: unsupported data.
constexpr std::uint16_t kCloseSentSecondFirst = 1007;  ///< The first after 1005 and 1006, which no frame carries: `kCloseInvalidData`.
constexpr std::uint16_t kCloseSentSecondLast = 1014;   ///< The last the registry defines: a bad gateway.
constexpr std::uint16_t kClosePrivateFirst = 3000;     ///< The first of the codes for libraries, frameworks and applications.
constexpr std::uint16_t kClosePrivateLast = 4999;      ///< The last of them.

/**
 * @brief A frame refused.
 * @param code The code the connection closes with.
 * @return The result that says so.
 */
FrameResult Refused(std::uint16_t code) { return {.state = FrameState::kRefused, .opcode = WebSocketOpcode::kBinary, .length = 0, .payload_bytes = 0, .close_code = code}; }

/**
 * @brief Whether an opcode is one RFC 6455 defines and the server takes.
 * @param opcode The four opcode bits.
 * @return `true` for text, binary, close, ping and pong; `false` for a continuation and every opcode RFC 6455 leaves undefined.
 */
bool IsTakenOpcode(unsigned opcode) {
  switch (static_cast<WebSocketOpcode>(opcode)) {
    case WebSocketOpcode::kText:
    case WebSocketOpcode::kBinary:
    case WebSocketOpcode::kClose:
    case WebSocketOpcode::kPing:
    case WebSocketOpcode::kPong:
      return true;
    case WebSocketOpcode::kContinuation:
      return false;
  }
  return false;
}

/**
 * @brief Whether a close frame may carry a code.
 * @param code The code.
 * @return `true` for `kCloseSentFirst` to `kCloseSentLast`, `kCloseSentSecondFirst` to `kCloseSentSecondLast`, and `kClosePrivateFirst` to `kClosePrivateLast`; `false` for every other.
 */
bool IsSendableCloseCode(std::uint16_t code) {
  return (code >= kCloseSentFirst && code <= kCloseSentLast) || (code >= kCloseSentSecondFirst && code <= kCloseSentSecondLast) ||
         (code >= kClosePrivateFirst && code <= kClosePrivateLast);
}

/**
 * @brief Whether some bytes are UTF-8.
 * @param text The bytes.
 * @return `true` if every sequence in them is well formed, `false` if one is not.
 */
bool IsUtf8(std::string_view text) {
  while (!text.empty()) {
    const Utf8Step step = NextCodePoint(text);
    if (IsMalformed(step)) {
      return false;
    }
    text.remove_prefix(step.bytes);
  }
  return true;
}

/**
 * @brief The most bytes a frame's payload may have.
 * @param opcode What the frame holds, one `IsTakenOpcode()` takes.
 * @return `kWebSocketTextBytesMax` for text, `kWebSocketBinaryBytesMax` for binary, `kWebSocketControlBytesMax` for a control frame.
 */
std::size_t PayloadBytesMax(WebSocketOpcode opcode) {
  switch (opcode) {
    case WebSocketOpcode::kText:
      return kWebSocketTextBytesMax;
    case WebSocketOpcode::kBinary:
      return kWebSocketBinaryBytesMax;
    case WebSocketOpcode::kContinuation:
    case WebSocketOpcode::kClose:
    case WebSocketOpcode::kPing:
    case WebSocketOpcode::kPong:
      break;
  }
  return kWebSocketControlBytesMax;
}

/**
 * @brief Reads a length written over several bytes, the highest first.
 * @param bytes The bytes.
 * @return The length.
 */
std::uint64_t BigEndian(std::span<const char> bytes) {
  std::uint64_t value = 0;
  for (const char byte : bytes) {
    value = (value << kByteBits) | static_cast<unsigned char>(byte);
  }
  return value;
}

/**
 * @brief Checks what a whole frame holds that its head cannot say: a text frame's UTF-8, and a close frame's code and reason.
 * @param opcode What the frame holds.
 * @param payload Its unmasked payload.
 * @param result The frame's result, whole; its `close_code` is set for a close frame with a code.
 * @return @p result, or a refusal.
 */
FrameResult CheckPayload(WebSocketOpcode opcode, std::string_view payload, FrameResult result) {
  if (opcode == WebSocketOpcode::kText && !IsUtf8(payload)) {
    return Refused(kCloseInvalidData);
  }
  if (opcode != WebSocketOpcode::kClose || payload.empty()) {
    return result;
  }
  if (payload.size() < kCloseCodeBytes) {
    return Refused(kCloseProtocolError);
  }
  const auto code = static_cast<std::uint16_t>(BigEndian(payload.substr(0, kCloseCodeBytes)));
  if (!IsSendableCloseCode(code)) {
    return Refused(kCloseProtocolError);
  }
  if (!IsUtf8(payload.substr(kCloseCodeBytes))) {
    return Refused(kCloseInvalidData);
  }
  result.close_code = code;
  return result;
}

}  // namespace

FrameResult ReadClientFrame(std::span<const char> received, std::span<char> payload) {
  if (received.size() < kBaseHeadBytes) {
    return {};
  }
  const auto first = static_cast<unsigned>(static_cast<unsigned char>(received.front()));
  const auto second = static_cast<unsigned>(static_cast<unsigned char>(received.subspan(1).front()));
  const unsigned opcode_bits = first & kOpcodeBits;
  if ((first & kReservedBits) != 0 || !IsTakenOpcode(opcode_bits) || (first & kFinBit) == 0 || (second & kMaskBit) == 0) {
    return Refused(kCloseProtocolError);
  }
  const auto opcode = static_cast<WebSocketOpcode>(opcode_bits);
  const unsigned length_bits = second & kLengthBits;
  std::size_t head = kBaseHeadBytes;
  std::uint64_t length = length_bits;
  if (length_bits == kLength16Marker || length_bits == kLength64Marker) {
    const std::size_t bytes = length_bits == kLength16Marker ? kLength16Bytes : kLength64Bytes;
    if (received.size() < head + bytes) {
      return {};
    }
    length = BigEndian(received.subspan(head, bytes));
    head += bytes;
    // RFC 6455 section 5.2 has a length written in as few bytes as it needs, and the highest bit of eight bytes clear.
    const std::uint64_t shortest = length_bits == kLength16Marker ? kLength16Marker : kLength16Max + 1;
    if (length < shortest || (length & kLength64HighBit) != 0) {
      return Refused(kCloseProtocolError);
    }
  }
  if ((opcode_bits & kControlBit) != 0 && length > kWebSocketControlBytesMax) {
    return Refused(kCloseProtocolError);
  }
  if (length > PayloadBytesMax(opcode) || length > payload.size()) {
    return Refused(kCloseTooBig);
  }
  const auto size = static_cast<std::size_t>(length);
  if (received.size() < head + kMaskKeyBytes + size) {
    return {};
  }
  std::array<char, kMaskKeyBytes> mask{};
  std::ranges::copy(received.subspan(head, kMaskKeyBytes), mask.begin());
  std::size_t index = 0;
  std::ranges::transform(received.subspan(head + kMaskKeyBytes, size), payload.begin(), [&mask, &index](char byte) {
    return static_cast<char>(static_cast<unsigned char>(byte) ^ static_cast<unsigned char>(mask.at(index++ % kMaskKeyBytes)));
  });
  const FrameResult whole{.state = FrameState::kComplete, .opcode = opcode, .length = head + kMaskKeyBytes + size, .payload_bytes = size, .close_code = 0};
  return CheckPayload(opcode, std::string_view(payload.data(), size), whole);
}

std::size_t WriteServerFrame(WebSocketOpcode opcode, std::span<const char> payload, std::span<char> out) {
  const auto opcode_bits = static_cast<unsigned>(opcode);
  if ((opcode_bits & kControlBit) != 0 && payload.size() > kWebSocketControlBytesMax) {
    return 0;
  }
  std::array<char, kWebSocketFrameHeadBytesMax> head{};
  head.front() = static_cast<char>(kFinBit | opcode_bits);
  std::size_t head_size = kBaseHeadBytes;
  std::size_t length_bytes = 0;
  if (payload.size() < kLength16Marker) {
    head.at(1) = static_cast<char>(payload.size());
  } else {
    const bool two = payload.size() <= kLength16Max;
    head.at(1) = static_cast<char>(two ? kLength16Marker : kLength64Marker);
    length_bytes = two ? kLength16Bytes : kLength64Bytes;
  }
  for (std::size_t index = 0; index < length_bytes; ++index) {
    const auto shift = static_cast<unsigned>((length_bytes - 1 - index) * kByteBits);
    head.at(head_size + index) = static_cast<char>((static_cast<std::uint64_t>(payload.size()) >> shift) & kByteMask);
  }
  head_size += length_bytes;
  if (head_size + payload.size() > out.size()) {
    return 0;
  }
  std::ranges::copy(std::span<const char>(head).first(head_size), out.begin());
  std::ranges::copy(payload, out.begin() + static_cast<std::ptrdiff_t>(head_size));
  return head_size + payload.size();
}

std::size_t WriteCloseFrame(std::uint16_t code, std::span<char> out) {
  const std::array<char, kCloseCodeBytes> bytes{static_cast<char>(code >> kByteBits), static_cast<char>(code & kByteMask)};
  return WriteServerFrame(WebSocketOpcode::kClose, code == 0 ? std::span<const char>{} : std::span<const char>(bytes), out);
}

}  // namespace prvsly::http
