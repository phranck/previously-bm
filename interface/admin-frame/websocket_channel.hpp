/**
 * @file websocket_channel.hpp
 * @brief What one browser and a route say to each other over a WebSocket: the messages the browser sends, and the bytes the route has for it.
 *
 * A route opens a WebSocket with `Answer::OpenWebSocket()`. Once the `101` is
 * out, the connection hands each whole message the browser sends to the
 * channel (`Take()`), and asks the channel at every step of the server for
 * what it has to send (`Next()`). Ping, pong and close are answered inside the
 * connection and never reach the channel. The channel belongs to the route,
 * not to the answer or the connection, and outlives the connection; the
 * connection tells it when it ends, so the route can hand it to another
 * browser.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_CHANNEL_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_CHANNEL_HPP_

#include "interface/admin-http/websocket_frame.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::admin {

/** @brief What `WebSocketChannel::Next()` has for the browser. */
struct ChannelOutput {
  std::size_t bytes = 0;          ///< The bytes written into the room `Next()` was given, sent as one binary message; `0` for none, which is the default.
  std::uint16_t close_code = 0;   ///< The code the connection closes with after those bytes, such as `http::kCloseNormal`; `0` to stay open, which is the default.
};

/** @brief The messages of one browser over one open WebSocket, both ways. */
class WebSocketChannel {
public:
  WebSocketChannel() = default;
  WebSocketChannel(const WebSocketChannel &) = delete;
  WebSocketChannel &operator=(const WebSocketChannel &) = delete;
  WebSocketChannel(WebSocketChannel &&) = delete;
  WebSocketChannel &operator=(WebSocketChannel &&) = delete;
  virtual ~WebSocketChannel() = default;

  /**
   * @brief Takes one whole message the browser sent.
   * @param kind `http::WebSocketOpcode::kText`, at most `http::kWebSocketTextBytesMax` bytes of UTF-8, or `http::WebSocketOpcode::kBinary`, at most `http::kWebSocketBinaryBytesMax` bytes.
   * @param payload The message's bytes, unmasked; only valid during the call.
   * @param now The time in seconds on the server's clock.
   * @return `true` once the message is taken; `false` if the channel has no room for it yet. The connection then keeps it, reads nothing after it, and hands it over again at the next step of the server, so the browser's sending waits as the socket fills.
   */
  [[nodiscard]] virtual bool Take(http::WebSocketOpcode kind, std::span<const char> payload, double now) = 0;

  /**
   * @brief Writes what the channel has for the browser now.
   * @param now The time in seconds on the server's clock.
   * @param out Room for one message: `http::kWebSocketBinaryBytesMax` bytes.
   * @return The bytes written, sent as one binary message, and whether the connection closes after them; nothing and staying open if the channel has nothing now.
   */
  [[nodiscard]] virtual ChannelOutput Next(double now, std::span<char> out) = 0;

  /**
   * @brief Takes note that the connection of this channel has ended: the browser closed it, a frame broke the protocol, a write came too late, the channel closed it, or the server is closing.
   *
   * The connection calls it exactly once, when it is destroyed, whether or not
   * the `101` went out. After it the channel may be handed to another browser.
   */
  virtual void Ended() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_CHANNEL_HPP_
