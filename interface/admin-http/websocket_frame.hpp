/**
 * @file websocket_frame.hpp
 * @brief The frames of a WebSocket, RFC 6455 section 5: one a browser sent, read and unmasked, and one the server sends, written.
 *
 * The server takes only whole messages in one frame each. A frame that is
 * not masked, that sets a reserved bit, that has an opcode RFC 6455 does not
 * define, that is a piece of a message, or that names its length in more
 * bytes than it needs breaks the protocol, and the connection closes with
 * `kCloseProtocolError`. A text frame past `kWebSocketTextBytesMax` or a
 * binary one past `kWebSocketBinaryBytesMax` closes it with `kCloseTooBig`,
 * as soon as its head names the length, so such a frame never fills the
 * receive buffer. A text frame that is not UTF-8 closes it with
 * `kCloseInvalidData`. The server's own frames are whole and not masked.
 * Pure, so `websocket_frame_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_WEBSOCKET_FRAME_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_WEBSOCKET_FRAME_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::http {

/// What a frame holds, RFC 6455 section 5.2. The values are the frame's four opcode bits.
enum class WebSocketOpcode : std::uint8_t {
  kContinuation = 0x0,  ///< The next piece of a message, which the server refuses.
  kText = 0x1,          ///< A message of UTF-8 text.
  kBinary = 0x2,        ///< A message of bytes; the default.
  kClose = 0x8,         ///< The end of the connection, with a code and a reason or with none.
  kPing = 0x9,          ///< A question the other side answers with a `kPong` carrying the same bytes.
  kPong = 0xA,          ///< The answer to a `kPing`, or a sign of life on its own.
};

/// The code of a close that ends a connection as planned: `1000`.
inline constexpr std::uint16_t kCloseNormal = 1000;

/// The code of a close because the server's side goes away, such as a service that stops: `1001`.
inline constexpr std::uint16_t kCloseGoingAway = 1001;

/// The code of a close because a frame broke the protocol: `1002`.
inline constexpr std::uint16_t kCloseProtocolError = 1002;

/// The code of a close because a text frame was not UTF-8, or a message's content was not what the route takes: `1007`.
inline constexpr std::uint16_t kCloseInvalidData = 1007;

/// The code of a close because a message broke what the route allows, such as a login it refuses: `1008`.
inline constexpr std::uint16_t kClosePolicy = 1008;

/// The code of a close because a message was larger than the server takes: `1009`.
inline constexpr std::uint16_t kCloseTooBig = 1009;

/// The most bytes of a text message: `256`, room for a small JSON object such as a login and a terminal's size.
inline constexpr std::size_t kWebSocketTextBytesMax = 256;

/// The most bytes of a binary message: `4096`, what a browser sends at once when text is pasted into a terminal.
inline constexpr std::size_t kWebSocketBinaryBytesMax = 4096;

/// The most bytes of a control frame (`kClose`, `kPing`, `kPong`): `125`, as RFC 6455 section 5.5 has it.
inline constexpr std::size_t kWebSocketControlBytesMax = 125;

/// The most bytes of a frame's head: `14`, two, eight for the longest length, and four for the mask.
inline constexpr std::size_t kWebSocketFrameHeadBytesMax = 14;

/// The most bytes of a frame the server sends: `kWebSocketFrameHeadBytesMax` and `kWebSocketBinaryBytesMax`.
inline constexpr std::size_t kWebSocketFrameBytesMax = kWebSocketFrameHeadBytesMax + kWebSocketBinaryBytesMax;

/// How far a frame is.
enum class FrameState : std::uint8_t {
  kComplete,    ///< The frame is whole and read; its payload is unmasked.
  kIncomplete,  ///< More bytes are needed; nothing is wrong yet. The default.
  kRefused,     ///< The frame breaks the protocol or a limit; the connection closes with `FrameResult::close_code`.
};

/** @brief What `ReadClientFrame()` found. */
struct FrameResult {
  FrameState state = FrameState::kIncomplete;             ///< How far the frame is; `kIncomplete` by default.
  WebSocketOpcode opcode = WebSocketOpcode::kBinary;      ///< For `kComplete`: what the frame holds; `kBinary` by default.
  std::size_t length = 0;                                 ///< For `kComplete`: the frame's bytes, head and payload; `0` by default and otherwise.
  std::size_t payload_bytes = 0;                          ///< For `kComplete`: the payload's bytes, unmasked into the caller's buffer; `0` by default and otherwise.
  /// For `kRefused`: the code the connection closes with, `kCloseProtocolError`, `kCloseInvalidData` or `kCloseTooBig`. For a `kClose` frame that is `kComplete`: the code the browser sent, or `0` for none. `0` by default and otherwise.
  std::uint16_t close_code = 0;
};

/**
 * @brief Reads the frame a browser's bytes start with.
 * @param received The bytes received so far, from the start of a frame; the next frame may follow.
 * @param payload Where the unmasked payload goes, room for `kWebSocketBinaryBytesMax` bytes or more; a payload larger than it is refused with `kCloseTooBig`.
 * @return Whether the frame is whole, not yet whole or refused. Only a whole one writes @p payload.
 */
[[nodiscard]] FrameResult ReadClientFrame(std::span<const char> received, std::span<char> payload);

/**
 * @brief Writes one whole frame of the server, not masked.
 * @param opcode What it holds.
 * @param payload Its bytes, any number; a control frame's at most `kWebSocketControlBytesMax`.
 * @param out Where the frame goes.
 * @return The bytes written; `0` if they do not fit @p out or a control frame's payload is too large, with nothing written.
 */
[[nodiscard]] std::size_t WriteServerFrame(WebSocketOpcode opcode, std::span<const char> payload, std::span<char> out);

/**
 * @brief Writes the server's close frame with a code and no reason.
 * @param code The code, such as `kCloseGoingAway`; `0` writes a close frame without one, as the answer to a browser's close that had none.
 * @param out Where the frame goes.
 * @return The bytes written, `4`, or `2` without a code; `0` if they do not fit @p out.
 */
[[nodiscard]] std::size_t WriteCloseFrame(std::uint16_t code, std::span<char> out);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_WEBSOCKET_FRAME_HPP_
