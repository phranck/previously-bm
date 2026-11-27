/**
 * @file websocket_rig.hpp
 * @brief What the tests of a WebSocket write and read on the wire: the handshake, a browser's frames, the server's.
 *
 * `connection_test.cpp` tests the connection's WebSockets with them, and
 * `terminal_routes_test.cpp` the Terminal's over a real connection. Only tests
 * include this file.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_RIG_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_RIG_HPP_

#include "interface/admin-frame/frame_rig.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The `Sec-WebSocket-Key` of RFC 6455 section 1.3: `dGhlIHNhbXBsZSBub25jZQ==`.
inline constexpr std::string_view kRigWebSocketKey = "dGhlIHNhbXBsZSBub25jZQ==";

/// The accept value RFC 6455 section 1.3 gives for `kRigWebSocketKey`: `s3pPLMBiTxaQ9kYGzzhZRbK+xOo=`.
inline constexpr std::string_view kRigWebSocketAccept = "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=";

inline constexpr unsigned kRigFrameText = 0x81U;    ///< The first byte of a whole text message: FIN and opcode `1`.
inline constexpr unsigned kRigFrameBinary = 0x82U;  ///< The first byte of a whole binary message: FIN and opcode `2`.
inline constexpr unsigned kRigFrameClose = 0x88U;   ///< The first byte of a close: FIN and opcode `8`.
inline constexpr unsigned kRigFramePing = 0x89U;    ///< The first byte of a ping: FIN and opcode `9`.
inline constexpr unsigned kRigFramePong = 0x8AU;    ///< The first byte of a pong: FIN and opcode `10`.

inline constexpr unsigned kRigMaskedBit = 0x80U;    ///< The bit of the second byte that says a browser's frame is masked.
inline constexpr unsigned kRigLength16 = 126U;      ///< The length bits that say two bytes of length follow.
inline constexpr std::size_t kRigShortLengthMax = 125;  ///< The longest length the second byte holds itself.
inline constexpr unsigned kRigByteShift = 8U;       ///< The bits of a byte.
inline constexpr unsigned kRigLowByte = 0xFFU;      ///< The bits of the lower byte.

/// The mask of the tests' browser frames: `11 22 33 44`.
inline constexpr std::array<unsigned char, 4> kRigMask{0x11U, 0x22U, 0x33U, 0x44U};

/**
 * @brief The head of a frame up to its payload, without a mask.
 * @param first The first byte: FIN and the opcode.
 * @param size The payload's bytes, at most `0xFFFF`.
 * @param masked Whether the mask bit is set.
 * @return The bytes.
 */
inline std::string FrameHead(unsigned first, std::size_t size, bool masked) {
  const unsigned mask_bit = masked ? kRigMaskedBit : 0U;
  std::string head(1, static_cast<char>(first));
  if (size <= kRigShortLengthMax) {
    head += static_cast<char>(mask_bit | static_cast<unsigned>(size));
    return head;
  }
  head += static_cast<char>(mask_bit | kRigLength16);
  head += static_cast<char>((size >> kRigByteShift) & kRigLowByte);
  head += static_cast<char>(size & kRigLowByte);
  return head;
}

/**
 * @brief A frame as a browser sends it, masked with `kRigMask`.
 * @param first The first byte.
 * @param payload The payload, at most `0xFFFF` bytes.
 * @return The bytes.
 */
inline std::string ClientFrame(unsigned first, std::string_view payload) {
  std::string frame = FrameHead(first, payload.size(), true);
  for (const unsigned char byte : kRigMask) {
    frame += static_cast<char>(byte);
  }
  for (std::size_t place = 0; place < payload.size(); ++place) {
    frame += static_cast<char>(static_cast<unsigned char>(payload.at(place)) ^ kRigMask.at(place % kRigMask.size()));
  }
  return frame;
}

/**
 * @brief A frame as the server sends it, not masked.
 * @param first The first byte.
 * @param payload The payload, at most `0xFFFF` bytes.
 * @return The bytes.
 */
inline std::string ServerFrame(unsigned first, std::string_view payload) { return FrameHead(first, payload.size(), false) + std::string(payload); }

/**
 * @brief The two bytes of a close code.
 * @param code The code.
 * @return Them, the higher first.
 */
inline std::string CodeBytes(std::uint16_t code) { return {static_cast<char>(code >> kRigByteShift), static_cast<char>(code & kRigLowByte)}; }

/**
 * @brief A close frame of the server.
 * @param code The code.
 * @return Its bytes.
 */
inline std::string ServerClose(std::uint16_t code) { return ServerFrame(kRigFrameClose, CodeBytes(code)); }

/**
 * @brief A WebSocket's opening handshake, as a browser on `kRigHost` sends it.
 * @param path The route.
 * @param protocol The `Sec-WebSocket-Protocol` it offers.
 * @param origin The `Origin` header; none if empty. `kRigOwnPage` is this machine's own page.
 * @param key The `Sec-WebSocket-Key`; `kRigWebSocketKey` by default.
 * @param cookie The `Cookie` header, as `CookieOf()` makes it; none if empty, which is the default.
 * @return The request.
 */
inline std::string WebSocketHandshake(std::string_view path, std::string_view protocol, std::string_view origin, std::string_view key = kRigWebSocketKey,
                                      std::string_view cookie = {}) {
  std::string request = "GET " + std::string(path) + " HTTP/1.1\r\nHost: " + std::string(kRigHost) +
                        "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + std::string(key) +
                        "\r\nSec-WebSocket-Protocol: " + std::string(protocol) + "\r\n";
  if (!origin.empty()) {
    request += "Origin: " + std::string(origin) + "\r\n";
  }
  if (!cookie.empty()) {
    request += "Cookie: " + std::string(cookie) + "\r\n";
  }
  return request + "\r\n";
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_RIG_HPP_
