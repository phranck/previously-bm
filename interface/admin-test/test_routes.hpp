/**
 * @file test_routes.hpp
 * @brief The routes only a test build has: the screen, keys, the mouse, the test card, the log and removal of the Wi-Fi file.
 *
 * They let anyone signed in operate NeXTSTEP, so a release never has them
 * (`docs/adr/0007`). Every route needs a session; the
 * frame sees to that before the set is asked, but for the claim code, which
 * the test loop reads to claim a Pi that has no password yet. A new kernel goes on the card
 * through the route every build has (`KernelRoutes` in
 * `interface/admin-kernel/kernel_routes.hpp`).
 *
 * | Route                                 | What it does                                           |
 * |---------------------------------------|--------------------------------------------------------|
 * | `GET /api/test/screen`                | The screen as a binary PPM (`TestMachine::Screen()`).  |
 * | `POST /api/test/key?usage&pressed`    | A key (`TestMachine::Key()`).                          |
 * | `POST /api/test/mouse?dx&dy&buttons`  | The mouse (`TestMachine::Mouse()`).                    |
 * | `POST /api/test/card?show`            | The test card (`TestMachine::Card()`).                 |
 * | `POST /api/test/remove-wifi`          | Removes the Wi-Fi file (`TestMachine::RemoveWifi()`).  |
 * | `GET /api/test/log`                   | The log as plain text (`TestMachine::OpenLog()`).      |
 * | `GET /api/test/claim-code`            | `{"code":"..."}`, the claim code the screen shows (`TestMachine::ClaimCode()`); without a session. |
 *
 * Each screenshot and each log goes out in a body of its own, lent until its
 * connection is done with it (`BodyLeases`): a screenshot in one of
 * `kTestScreensLent` copies, since the capture's buffer is written over by
 * the next picture taken, a log in one the machine lends. A request that
 * finds every body of its kind lent is answered `503` with
 * `kReasonBodiesBusy`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_TEST_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_TEST_ROUTES_HPP_

#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-test/test_machine.hpp"

#include <string_view>

namespace prvsly::admin {

/// How many screenshots go out at once: `2`. Each is a copy of the capture's PPM, megabytes for a NeXT's screen, kept for the next once it is out; a third request while two still go out is answered `503` with `kReasonBodiesBusy`.
inline constexpr std::size_t kTestScreensLent = 2;

/** @brief The set of routes of a test build. */
class TestRoutes final : public Routes {
public:
  /**
   * @brief The routes over a machine.
   * @param machine What the routes drive; it outlives the set.
   */
  explicit TestRoutes(TestMachine &machine) : m_pMachine(&machine) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for `GET /api/test/claim-code`, `kSession` for the other routes in the table of the file; `kNone` for any other path and for another method on one of them.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request.
   * @param answer Where the answer goes: `{"ok":true}`, the screen or the log as a body, or a refusal with the machine's reason.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  /**
   * @brief Answers with a reply of the machine.
   * @param reply The reply; a `200` becomes `{"ok":true}`, any other status a refusal that names `TestApiReply::Reason()`.
   * @param answer Where the answer goes.
   */
  static void Respond(const TestApiReply &reply, Answer &answer);

  /**
   * @brief Answers `GET /api/test/screen`.
   * @param answer Where the answer goes.
   */
  void ShowScreen(Answer &answer);

  /**
   * @brief Answers `GET /api/test/claim-code`: `{"code":"..."}`, or `404` with `test.no-claim-code` while the machine shows none.
   * @param answer Where the answer goes.
   */
  void ShowClaimCode(Answer &answer);

  /**
   * @brief Answers `GET /api/test/log`.
   * @param answer Where the answer goes.
   */
  void ShowLog(Answer &answer);

  TestMachine *m_pMachine;               ///< What the routes drive; never null.
  BodyLeases<HeldBytesBody, kTestScreensLent> m_Screens;  ///< The screenshots still going out, each a copy of the capture's PPM; none lent at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_TEST_ROUTES_HPP_
