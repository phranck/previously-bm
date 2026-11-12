/**
 * @file system_routes.hpp
 * @brief Native HTTP endpoints for structured machine state and Previous control.
 *
 * Exposes the current platform, emulator and Next settings directly as JSON,
 * with the counters the NeXT's speed is measured by and whether the F12 menu
 * shows (`emulator/previous/machine/state.hpp`), never screenshot bytes or a
 * second protocol envelope. It streams the NeXT's run state as it changes
 * (`state_stream.hpp`). Every build offers these routes while the `utcp`
 * setting is enabled.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_ROUTES_HPP_

#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/stream_count.hpp"
#include "interface/admin-utcp/state_stream.hpp"

#include <array>
#include <cstddef>

namespace prvsly::admin {

/// The most streams of `GET /api/test/events` open at once, from all sources: `2`. The admin has `kConnectionSlots` connections, and Activity Monitor may hold `kStreamsInAll` of them.
inline constexpr std::size_t kTestStreamsInAll = 2;

/// The most streams of `GET /api/test/events` one source holds open: `2`, all of them.
inline constexpr std::size_t kTestStreamsPerSource = 2;

/** @brief The admin's native structured-state and Previous-control routes. */
class SystemRoutes final : public Routes {
public:
  /**
   * @brief Creates the routes over the current machine and emulator.
   * @param platform The kernel facts and version.
   * @param emulator The running NeXT.
   */
  SystemRoutes(Platform &platform, EmulatorSource &emulator);

  /**
   * @brief Names the session-protected native operations.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kSession` for a native operation, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Handles one native state or control request.
   * @param request The request and, for a drive change, its JSON object body.
   * @param answer The direct JSON response or refusal; for `GET /api/test/events` a stream of the run state, or `403` with `kReasonAnotherOrigin` for a page of another origin and `503` with `kReasonTooManyStreams` where no stream is left.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  /**
   * @brief Opens a stream of the run state for the browser that asked.
   * @param request The request, which carries no query and no body.
   * @param answer Where the stream, or the refusal, goes.
   */
  void OpenEvents(const Request &request, Answer &answer);

  Platform *m_pPlatform = nullptr;        ///< The kernel facts and version; never null after construction.
  EmulatorSource *m_pEmulator = nullptr;  ///< The running NeXT; never null after construction.
  JsonBodies m_Bodies;                    ///< The JSON responses still going out; none held at the start.
  StreamCount m_StreamCount{StreamLimits{.per_source = kTestStreamsPerSource, .in_all = kTestStreamsInAll}};  ///< The streams of the run state that are open; none at the start.
  std::array<StateStream, kTestStreamsInAll> m_Streams;  ///< One stream for each there can be, which `m_StreamCount` counts out; all free at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_ROUTES_HPP_
