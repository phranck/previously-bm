/**
 * @file routes.hpp
 * @brief A set of routes the frame asks after its own: the files of the interface, the calls a test build adds.
 *
 * The frame decides about the request first (host, origin, size) and answers
 * its own routes. A request it has no route for goes to each set it was given,
 * in order, and the first set that knows the route answers it. The frame, not
 * the set, makes sure a route that needs a session gets one. Every set is also
 * told the time at every step of the server, so one that keeps a history keeps
 * it while no request comes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_ROUTES_HPP_

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/request.hpp"
#include "interface/admin-http/request_head.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief Who may use a route. */
enum class RouteAccess : std::uint8_t {
  kNone,     ///< The set has no such route, so the frame asks the next set; the default.
  kPublic,   ///< Anybody who reaches the admin, signed in or not; the interface's files are this, since the page that asks for a password must load first.
  kSession,  ///< Only a browser with a session; the frame refuses any other with `403` before the set sees the request.
};

/** @brief A set of routes. */
class Routes {
public:
  Routes() = default;
  Routes(const Routes &) = delete;
  Routes &operator=(const Routes &) = delete;
  Routes(Routes &&) = delete;
  Routes &operator=(Routes &&) = delete;
  virtual ~Routes() = default;

  /**
   * @brief Whether the set has a route, and who may use it.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kNone` for a route the set does not have.
   */
  [[nodiscard]] virtual RouteAccess AccessOf(http::Method method, std::string_view path) const = 0;

  /**
   * @brief Answers a request for a route `AccessOf()` named, from a browser that may use it.
   * @param request The request, its body read if it was no larger than `kBodyBytesMax`.
   * @param answer Where the answer goes; empty when called.
   */
  virtual void Handle(const Request &request, Answer &answer) = 0;

  /**
   * @brief Lets the set keep up with the time, whether or not anybody asks: a set that keeps a history, such as a load average, takes its sample here, and a set with work that takes minutes, such as a copy, moves it on here.
   * @param now The time in seconds on the server's clock.
   *
   * The server calls it once at every step (`Server::Serve()`), through
   * `Frame::Tick()`, so the work goes on while the admin keeps answering. It
   * does nothing unless the set says otherwise.
   */
  virtual void Tick(double now) { static_cast<void>(now); }
};

/**
 * @brief Whether one of the sets has a route, as the frame looks for the set that answers it.
 * @param sets The sets, as the frame is given them.
 * @param method The request's method.
 * @param path The request's path without its query.
 * @return `true` if a set's `Routes::AccessOf()` is other than `kNone`; `false` for no set, and for an empty @p sets.
 */
[[nodiscard]] inline bool IsRegistered(std::span<Routes *const> sets, http::Method method, std::string_view path) {
  return std::ranges::any_of(sets, [method, path](const Routes *routes) { return routes->AccessOf(method, path) != RouteAccess::kNone; });
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_ROUTES_HPP_
