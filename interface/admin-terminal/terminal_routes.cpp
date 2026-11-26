/**
 * @file terminal_routes.cpp
 * @brief The Terminal's route: see `terminal_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-terminal/terminal_routes.hpp"

#include "interface/admin-frame/access_routes.hpp"
#include "interface/admin-frame/capabilities.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/websocket_admission.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-http/websocket_frame.hpp"

#include <algorithm>
#include <optional>

namespace prvsly::admin {

RouteAccess TerminalRoutes::AccessOf(http::Method method, std::string_view path) const {
  if (method != http::Method::kGet || path != kPathTerminal || !m_pLink->Available()) {
    return RouteAccess::kNone;
  }
  return RouteAccess::kSession;
}

void TerminalRoutes::Handle(const Request &request, Answer &answer) {
  const std::optional<http::WebSocketAccept> accept = AdmitWebSocket(request, answer, kTerminalProtocol);
  if (!accept) {
    return;
  }
  // The frame let the request through for its session, so the cookie holds one of `kSessionIdChars` characters.
  // The link opens only while it is closed, and it closes only once the last session's connection has ended
  // (`TerminalChannel::Ended()`), so a failed `Open()` is the refusal of a second session.
  const std::optional<std::string_view> cookie = SessionCookieOf(request);
  if (!cookie || cookie->size() != m_Session.size() || !m_pLink->Open()) {
    answer.Refuse(http::kStatusUnavailable, kReasonTooManyStreams);
    return;
  }
  std::ranges::copy(*cookie, m_Session.begin());
  m_Channel.Begin(request.source, request.now);
  answer.OpenWebSocket(m_Channel, *accept, kTerminalProtocol);
}

void TerminalRoutes::Tick(double now) {
  if (m_Channel.InUse() && !m_pSessions->Holds(std::string_view(m_Session.data(), m_Session.size()), now)) {
    m_Channel.Close(http::kClosePolicy);
  }
}

}  // namespace prvsly::admin
