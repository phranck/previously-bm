/**
 * @file frame.hpp
 * @brief What the admin decides about a request before and around its routes.
 *
 * The decisions come in one order. A request addressed to a name that is none
 * of this machine's is refused with `421`; a POST that does not say it comes
 * from this machine's own page is refused with `403`; a body larger than
 * `kBodyBytesMax` is refused with `413` unless the route takes it as it arrives
 * (`Routes::TakesBody()`), and the connection ends after the answer to such a
 * body either way; a POST for a
 * route about the password goes to it; any other POST needs a signed-in
 * session, or it is refused with `403`; and a route nobody has is `404`. The
 * routes themselves are `GET /api/health` here, the four of `AccessRoutes`, and
 * those of the `Routes` sets the frame was given. A restart or power-off a
 * route asks for goes ahead only if the `StartCheck` says the next start finds
 * its kernel.
 * Pure, so `frame_test.cpp` tests it on the host, as client calls would test
 * it against a running server.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_FRAME_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_FRAME_HPP_

#include "interface/admin-frame/access_routes.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/start_check.hpp"
#include "interface/admin-frame/start_guard.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief Refuses a head the parser refused.
 * @param status The status the parser named: `400`, `414`, `431`, `501` or `505`.
 * @param answer Where the refusal goes; the connection ends after it, since nothing says where the request ends.
 */
void RefuseHead(int status, Answer &answer);

/** @brief The admin's decisions about one request after another. */
class Frame {
public:
  /**
   * @brief A frame over a machine's password, sessions and attempts.
   * @param platform The machine; it outlives the frame.
   * @param password The machine's password, or `nullptr` if it has nothing to keep one with (see `AccessRoutes`).
   *        It outlives the frame.
   * @param sessions The browsers signed in; it outlives the frame.
   * @param attempts The wrong answers by source; it outlives the frame.
   * @param routes The sets of routes asked after the frame's own, in order; neither the span nor the sets
   *        are copied, so they outlive the frame. None by default.
   * @param starts The start counter's file, which `Power()` clears before a restart or a power-off; `nullptr`, the default, for a machine without one. It outlives the frame.
   * @param start_check Asked before a route's restart or power-off goes ahead; `false` refuses it with `409` and `kReasonKernelNotStartable`. `nullptr`, the default, for a machine that asks nothing. It outlives the frame.
   * @param proof The spans of this run, told of every request before it is answered (`StartProof::Arrives()`); `nullptr`, the default, for a machine that counts no starts. It outlives the frame.
   */
  Frame(Platform &platform, Password *password, Sessions &sessions, Attempts &attempts, std::span<Routes *const> routes = {}, StartsFile *starts = nullptr,
        StartCheck *start_check = nullptr, StartProof *proof = nullptr)
      : m_pPlatform(&platform), m_Access(platform, password, sessions, attempts), m_Routes(routes), m_pStarts(starts), m_pStartCheck(start_check),
        m_pProof(proof) {}

  /**
   * @brief Answers a request; the first one is counted like a start before anything else is done with it (`StartProof`).
   * @param request The request, its body read unless it follows unread (`BodyFollows()`).
   * @param answer Where the answer goes; empty when called. A route that takes a body that follows leaves the answer to a sink (`Answer::TakeBody()`).
   */
  void Handle(const Request &request, Answer &answer);

  /**
   * @brief How many requests the frame has answered.
   * @return The count of calls to `Handle()`, every answer counted whatever its status; `0` at the start.
   */
  [[nodiscard]] std::uint64_t Handled() const { return m_nHandled; }

  /**
   * @brief Whether the frame has a route, its own or one of a set it was given (`IsRegistered()`), so a request for it is never answered as a route nobody has.
   *
   * The discovery documents list only the operations this answers `true`
   * for (`CatalogRoutes`), so a build that leaves a set out, as a release
   * leaves out the test loop's, leaves its operations out of them as well.
   *
   * @param method The method.
   * @param path The path without its query.
   * @return `true` for `GET /api/health`, `GET` and `POST /api/session`, `POST /api/session/end`, `POST /api/password`, and every route a set has with that method; `false` for any other.
   */
  [[nodiscard]] bool Serves(http::Method method, std::string_view path) const;

  /**
   * @brief The claim code the machine shows on its screen while it has no password (`AccessRoutes::ClaimCodeShown()`).
   * @return The code; `std::nullopt` once the machine has a password, the code is spent, or none could be drawn. The view stays valid until the next request.
   */
  [[nodiscard]] std::optional<std::string_view> ClaimCode() { return m_Access.ClaimCodeShown(); }

  /**
   * @brief Restarts the machine or switches it off, once the answer that asked for it (`Answer::RequestPower()`) is out; the server calls it.
   *
   * A restart the admin asks for ends the boot cleanly, so the start counter
   * is cleared first (`ResetAdminStarts()`): restarts in a row, as a test
   * loop makes them, never count as starts the admin did not survive.
   *
   * @param action What the answer asked for, which the platform does (`Platform::Power()`).
   */
  void Power(PowerAction action);

  /**
   * @brief Tells every set of routes the frame holds the time (`Routes::Tick()`), once each, so each moves on the work it does between requests; the server calls it at every step.
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now);

private:
  /**
   * @brief Answers a request for a route that is none of the frame's own: the set's answer, or a refusal.
   * @param request The request, a POST among them from this machine's own page.
   * @param answer Where the answer goes: the first set's that has the route; otherwise `404`, but `403` for a POST from a browser without a session.
   */
  void ServeOthers(const Request &request, Answer &answer);

  /**
   * @brief Answers `GET /api/health`: the version and whether the configuration can be read.
   * @param answer Where the answer goes.
   */
  void ReportHealth(Answer &answer) const;

  /**
   * @brief Gives a request to the first set of routes that has its route.
   * @param request The request.
   * @param answer Where the answer goes: the set's, or `403` if the route needs a session the request has not.
   * @return `false` if no set has the route, and then nothing is written to @p answer.
   */
  [[nodiscard]] bool ServeRoutes(const Request &request, Answer &answer);

  /**
   * @brief Whether the set that has a route takes a body that follows its head unread (`Routes::TakesBody()`).
   * @param method The method.
   * @param path The path without its query.
   * @return The answer of the first set that has the route, as `ServeRoutes()` finds it; `false` if no set has it, which holds for the frame's own routes.
   */
  [[nodiscard]] bool RouteTakesBody(http::Method method, std::string_view path) const;

  Platform *m_pPlatform;    ///< The machine; never null.
  AccessRoutes m_Access;    ///< The routes about the password and the session.
  std::span<Routes *const> m_Routes;  ///< The sets of routes asked after the frame's own; none by default.
  std::uint64_t m_nHandled = 0;  ///< The requests answered so far; `0` at the start.
  StartsFile *m_pStarts;         ///< The start counter's file, from the constructor; `nullptr` for none.
  StartCheck *m_pStartCheck;     ///< What is asked before a restart, from the constructor; `nullptr` for nothing.
  StartProof *m_pProof;          ///< The spans of this run, from the constructor; `nullptr` for none.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_FRAME_HPP_
