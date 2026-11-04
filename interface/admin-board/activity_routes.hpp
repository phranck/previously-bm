/**
 * @file activity_routes.hpp
 * @brief The routes Activity Monitor reads: `GET /api/activity` and `GET /api/activity/stream`.
 *
 * Both only read, say nothing the windows they feed do not already show to
 * anybody who reaches the admin, and are open as the Python service's are. The
 * frame refuses a request for a name that is not this machine's before they
 * see it. The stream is a request a page makes of itself, so one that says it
 * comes from another page is refused, and a source that holds
 * `kStreamsPerSource` streams, or an admin that holds `kStreamsInAll`, takes no
 * more.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_ROUTES_HPP_

#include "interface/admin-board/activity_sampler.hpp"
#include "interface/admin-board/activity_stream.hpp"
#include "interface/admin-board/board_source.hpp"
#include "interface/admin-board/load_average.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/stream_count.hpp"

#include <array>
#include <string_view>

namespace prvsly::admin {

/** @brief The set of routes about what the board is doing. */
class ActivityRoutes final : public Routes {
public:
  /**
   * @brief The routes over a machine and its board.
   * @param platform The machine, for its model; it outlives the set.
   * @param board The board, for the rest; it outlives the set.
   */
  ActivityRoutes(const Platform &platform, const BoardSource &board) : m_pPlatform(&platform), m_pBoard(&board) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for `GET /api/activity` and `GET /api/activity/stream`; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request.
   * @param answer Where the answer goes: everything Activity Monitor draws for `/api/activity`; a stream for `/api/activity/stream`, or `403` with `kReasonAnotherOrigin` for a page of another origin and `503` with `kReasonTooManyStreams` where no stream is left.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Takes the load's sample when one is due, whether or not anybody asks.
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now) override;

private:
  /**
   * @brief Opens a stream for the browser that asked.
   * @param request The request.
   * @param answer Where the stream, or the refusal, goes.
   */
  void OpenStream(const Request &request, Answer &answer);

  const Platform *m_pPlatform;                                 ///< The machine; never null.
  const BoardSource *m_pBoard;                                 ///< The board; never null.
  LoadAverage m_Load;                                          ///< The load, fed by `Tick()`.
  ActivitySampler m_Sampler;                                   ///< The sampler the one-shot answers share.
  StreamCount m_Streams;                                       ///< The streams that are open.
  std::array<ActivityStream, kStreamsInAll> m_Pool;            ///< One stream for each there can be, which `m_Streams` counts out.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_ACTIVITY_ROUTES_HPP_
