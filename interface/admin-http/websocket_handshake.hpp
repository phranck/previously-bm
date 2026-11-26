/**
 * @file websocket_handshake.hpp
 * @brief The opening handshake of a WebSocket, RFC 6455 section 4.2: whether a request asks for one the right way, and the key the answer proves it read the request with.
 *
 * A request opens a WebSocket only as a `GET` over HTTP/1.1 whose `Upgrade`
 * names `websocket`, whose `Connection` names `Upgrade`, whose
 * `Sec-WebSocket-Version` is `13`, whose `Sec-WebSocket-Key` is sixteen bytes
 * in base64, and whose `Sec-WebSocket-Protocol` offers the protocol the route
 * speaks. Anything else is refused, so the route answers `400`. Which page
 * and which person may open one is the route's to check, not this file's.
 * Pure, so `websocket_handshake_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_HTTP_WEBSOCKET_HANDSHAKE_HPP_
#define PRVSLY_INTERFACE_ADMIN_HTTP_WEBSOCKET_HANDSHAKE_HPP_

#include "interface/admin-http/request_head.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::http {

/// The status of an answer that turns the connection into a WebSocket: `101`.
inline constexpr int kStatusSwitchingProtocols = 101;

/// The value of `Upgrade` that asks for a WebSocket, in any case, and that the answer names: `websocket`.
inline constexpr std::string_view kWebSocketUpgrade = "websocket";

/// The value of `Connection` that goes with an upgrade, in any case, and that the answer names: `Upgrade`.
inline constexpr std::string_view kConnectionUpgrade = "Upgrade";

/// The one `Sec-WebSocket-Version` the server speaks: `13`, RFC 6455's.
inline constexpr std::string_view kWebSocketVersion = "13";

/// The characters of a `Sec-WebSocket-Key`: `24`, sixteen bytes in base64 with two `=` at the end.
inline constexpr std::size_t kWebSocketKeyCharacters = 24;

/// The characters of a `Sec-WebSocket-Accept`: `28`, a SHA-1 digest's twenty bytes in base64.
inline constexpr std::size_t kWebSocketAcceptCharacters = 28;

/// What RFC 6455 section 1.3 has the server append to the client's key before it hashes it: `258EAFA5-E914-47DA-95CA-C5AB0DC85B11`.
inline constexpr std::string_view kWebSocketKeySuffix = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

/// The header that asks for an upgrade, and that the answer names: `Upgrade`.
inline constexpr std::string_view kHeaderUpgrade = "Upgrade";

/// The header that says what the connection does after the answer: `Connection`.
inline constexpr std::string_view kHeaderConnection = "Connection";

/// The header with the client's key: `Sec-WebSocket-Key`.
inline constexpr std::string_view kHeaderWebSocketKey = "Sec-WebSocket-Key";

/// The header with the version the client speaks: `Sec-WebSocket-Version`.
inline constexpr std::string_view kHeaderWebSocketVersion = "Sec-WebSocket-Version";

/// The header with the protocols the client offers, and in the answer the one the server picked: `Sec-WebSocket-Protocol`.
inline constexpr std::string_view kHeaderWebSocketProtocol = "Sec-WebSocket-Protocol";

/// The header of the answer that proves the server read the key: `Sec-WebSocket-Accept`.
inline constexpr std::string_view kHeaderWebSocketAccept = "Sec-WebSocket-Accept";

/// The value of `Sec-WebSocket-Accept`: `kWebSocketAcceptCharacters` characters of base64.
using WebSocketAccept = std::array<char, kWebSocketAcceptCharacters>;

/**
 * @brief The accept value for a client's key: base64 of the SHA-1 digest of the key followed by `kWebSocketKeySuffix`.
 * @param key The `Sec-WebSocket-Key` as the request has it, any text.
 * @return The value the answer's `Sec-WebSocket-Accept` carries.
 */
[[nodiscard]] WebSocketAccept WebSocketAcceptFor(std::string_view key);

/**
 * @brief Whether a request asks for a WebSocket the right way, offering a protocol.
 * @param head The request's head, read whole.
 * @param protocol The protocol the route speaks, such as `previously`; one of the names in `Sec-WebSocket-Protocol`, in its case, has to be it.
 * @return The accept value for the answer if the request is a `GET` over HTTP/1.1 whose `Upgrade` names `kWebSocketUpgrade` and whose `Connection` names `kConnectionUpgrade`, both in any case among the names of a list, whose `Sec-WebSocket-Version` is `kWebSocketVersion`, whose `Sec-WebSocket-Key` is `kWebSocketKeyCharacters` characters of base64 ending in two `=`, and whose `Sec-WebSocket-Protocol` names @p protocol; none if anything is missing or different.
 */
[[nodiscard]] std::optional<WebSocketAccept> CheckWebSocketHandshake(const RequestHead &head, std::string_view protocol);

}  // namespace prvsly::http

#endif  // PRVSLY_INTERFACE_ADMIN_HTTP_WEBSOCKET_HANDSHAKE_HPP_
