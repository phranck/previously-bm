/**
 * @file terminal_routes.hpp
 * @brief The route of the admin's Terminal: a WebSocket to the NeXT's Telnet.
 *
 * | Method | Path            | Access     | What it does |
 * |--------|-----------------|------------|--------------|
 * | `GET`  | `/api/terminal` | `kSession` | Opens the WebSocket of the Terminal (`TerminalChannel`), speaking `kTerminalProtocol`. |
 *
 * The route is there only while SLiRP runs (`TerminalLink::Available()`), so
 * `Capabilities::Terminal()` says `false` for a NeXT without Ethernet and a
 * handshake then finds no route, `404`. One session runs at a time: a second
 * handshake, and one while the last session's connection is still being
 * closed, is refused `503` with `kReasonTooManyStreams` before anything opens.
 * A handshake from another page is refused `403` with `kReasonAnotherOrigin`
 * (`AdmitWebSocket()`). The session that opened the Terminal is checked at
 * every step of the server, so signing out, or a new password, which signs
 * everybody out, ends the Terminal with `http::kClosePolicy`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_ROUTES_HPP_

#include "interface/admin-access/sessions.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-terminal/terminal_channel.hpp"
#include "interface/admin-terminal/terminal_link_port.hpp"

#include <cstddef>
#include <string_view>

namespace prvsly::admin {

/** @brief The Terminal's route, over the connection to the NeXT's Telnet. */
class TerminalRoutes final : public Routes {
public:
  /**
   * @brief The route over a link.
   * @param link The connection to the NeXT's Telnet; it outlives the routes.
   * @param sessions The admin's sessions, which the one that opened the Terminal is checked against; they outlive the routes.
   * @param log Where the line at a session's end goes; it outlives the routes.
   */
  TerminalRoutes(TerminalLink &link, Sessions &sessions, LogSink &log) : m_pLink(&link), m_pSessions(&sessions), m_Channel(link, log) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for `GET /api/terminal` while SLiRP runs; `kNone` for anything else, and for it while SLiRP does not run.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Opens the Terminal, or refuses it as this file's head says.
   * @param request The request, from a browser with a session.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Ends the Terminal once the session that opened it is no longer held.
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now) override;

private:
  TerminalLink *m_pLink;         ///< The connection to the NeXT's Telnet; never null.
  Sessions *m_pSessions;         ///< The admin's sessions; never null.
  TerminalChannel m_Channel;     ///< The one session's channel; set by the constructor.
  SessionId m_Session{};         ///< The session that opened the Terminal; zeros at the start, and meaningful only while `m_Channel` is in use.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TERMINAL_TERMINAL_ROUTES_HPP_
