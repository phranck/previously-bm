/**
 * @file machine_routes.hpp
 * @brief The routes about the machine itself: what it says about its build, and the restart.
 *
 * `GET /api/status` gives the model, the commit, whether the build is a test
 * build and `boot`, the name of the start the machine is in (`boot_name.hpp`),
 * which the test loop reads to tell what runs on a Pi and the admin's page
 * and the test loop read to tell that it came back, followed by the members
 * of the status's parts (`status_part.hpp`), such as whether the emulator
 * runs. The board's uptime is `GET /api/pi`'s (`pi_routes.hpp`), and
 * `uptime_seconds` in the status is the NeXT's running time
 * (`EmulatorRoutes`), as the page reads it. `POST /api/reboot`
 * restarts the machine after its answer is out, once the NeXT has switched
 * itself off (`Answer::RequestPower()` with `PowerAction::kRestart`). The
 * Pi's own restart at once and its switching off are `EmulatorRoutes`'s.
 * `GET /api/update` and `GET /api/updates` say that the machine has nowhere
 * to look for a newer build: the first gives the build that runs as
 * `installed`, `published` and `progress` as `null` and `newer` as `false`,
 * the second `automatic` as `false`, and both `kReasonUpdateNoSource` as
 * their `reason`. Those are the members the Python admin answers where no
 * release is known, so the page draws them as it does there. P063 (the HTTPS
 * client, which reads the releases on GitHub) replaces both answers. All four
 * need a session. The set is a part of the status itself, the whole of it,
 * which an answer to a change of the machine carries.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_MACHINE_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_MACHINE_ROUTES_HPP_

#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/status_part.hpp"

#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief The set of routes about the machine. */
class MachineRoutes final : public Routes, public StatusPart {
public:
  /**
   * @brief The routes over a machine.
   * @param platform The machine whose facts the status gives and which a reboot restarts; it outlives the set.
   * @param parts The parts of the status after the machine's facts, in order; neither the span nor the parts are copied, so they outlive the set. None by default.
   */
  explicit MachineRoutes(const Platform &platform, std::span<const StatusPart *const> parts = {}) : m_pPlatform(&platform), m_Parts(parts) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for `GET /api/status`, `GET /api/update`, `GET /api/updates` and `POST /api/reboot`; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request.
   * @param answer Where the answer goes: the status, the update or whether updates are looked for as JSON, or `{"ok":true}` with the restart asked for.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Writes the whole status's members: the model, the commit, whether the build is a test build and `boot`, a text or `null` where the platform names none, then each part's.
   * @param body The writer, inside an object that is open; it is left there.
   */
  void WriteStatus(json::Writer &body) const override;

private:
  /**
   * @brief Writes the update's members: `installed`, the commit of the build that runs or `null` where the platform names none; `published` and `progress`, `null`; `newer`, `false`; and `reason`, `kReasonUpdateNoSource`.
   * @param body The writer, inside an object that is open; it is left there.
   */
  void WriteUpdate(json::Writer &body) const;

  const Platform *m_pPlatform;              ///< The machine; never null.
  std::span<const StatusPart *const> m_Parts;  ///< The parts after the machine's facts; none by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_MACHINE_ROUTES_HPP_
