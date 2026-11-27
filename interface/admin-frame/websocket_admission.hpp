/**
 * @file websocket_admission.hpp
 * @brief Whether a browser may open a route's WebSocket: the page it comes from, and the handshake it asks with.
 *
 * A WebSocket is a request a page makes of itself, and a browser always sends
 * `Origin` with one, so one without `Origin` or with another page's is
 * refused. A browser does not hold another page's WebSocket to the rules a
 * `fetch()` keeps to, so the origin is the only thing that keeps another page
 * out. A request that is no WebSocket handshake, or does not offer the route's
 * protocol, is refused as unreadable.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_ADMISSION_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_ADMISSION_HPP_

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/origin.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-http/websocket_handshake.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief Lets a request open a WebSocket, or refuses it.
 * @param request The request.
 * @param answer Where a refusal goes: `403` with `kReasonAnotherOrigin` for a request without `Origin` or whose `Origin` names another page than this machine's (`FromThisPage()`); `400` with `kReasonUnreadable` for one that is no WebSocket handshake or does not offer @p protocol (`http::CheckWebSocketHandshake()`).
 * @param protocol The protocol the route speaks, which the request has to offer in `Sec-WebSocket-Protocol`.
 * @return The accept value the caller hands to `Answer::OpenWebSocket()`; none if @p answer refuses the request.
 */
[[nodiscard]] inline std::optional<http::WebSocketAccept> AdmitWebSocket(const Request &request, Answer &answer, std::string_view protocol) {
  const std::optional<std::string_view> origin = request.head->Header(kHeaderOrigin);
  if (!origin || !FromThisPage(*origin, request.head->host)) {
    answer.Refuse(http::kStatusForbidden, kReasonAnotherOrigin);
    return std::nullopt;
  }
  std::optional<http::WebSocketAccept> accept = http::CheckWebSocketHandshake(*request.head, protocol);
  if (!accept) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
  }
  return accept;
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_WEBSOCKET_ADMISSION_HPP_
