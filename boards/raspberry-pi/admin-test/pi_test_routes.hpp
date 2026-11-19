/**
 * @file pi_test_routes.hpp
 * @brief The routes only a test build has, whole: the Pi they drive, the routes over it, and the measurement routes of #157.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_ROUTES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_ROUTES_HPP_

#include "boards/raspberry-pi/admin-test/p157_routes.hpp"
#include "boards/raspberry-pi/admin-test/pi_test_machine.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-test/test_routes.hpp"

namespace prvsly {

/**
 * @brief The test build's routes and the Pi they drive.
 *
 * A new kernel goes on the card through the route every build has
 * (`admin::KernelRoutes`, over `CardKernelStore` in
 * `boards/raspberry-pi/admin/card_kernel_store.hpp`). The set asks the
 * measurement routes of #157 (`P157Routes`) first and the standard test
 * routes after them.
 */
class PiTestRoutes final : public admin::Routes {
public:
  /**
   * @brief The routes over this Pi.
   * @param claim_code Where the claim code the Pi shows is read (`PiTestMachine::ClaimCodeSource`).
   */
  explicit PiTestRoutes(PiTestMachine::ClaimCodeSource claim_code);
  PiTestRoutes(const PiTestRoutes &) = delete;
  PiTestRoutes &operator=(const PiTestRoutes &) = delete;
  PiTestRoutes(PiTestRoutes &&) = delete;
  PiTestRoutes &operator=(PiTestRoutes &&) = delete;
  ~PiTestRoutes() override = default;

  /**
   * @brief The set of routes, for the frame.
   * @return This set; it lives as long as this does.
   */
  [[nodiscard]] admin::Routes &Routes() { return *this; }

  /**
   * @brief Which routes the set has.
   * @param method The request's method.
   * @param path The request's path.
   * @return What `P157Routes` answers for its routes, and what the standard test routes answer for any other.
   */
  [[nodiscard]] admin::RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set, through the set that has it.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void Handle(const admin::Request &request, admin::Answer &answer) override;

private:
  PiTestMachine m_Machine;      ///< The Pi the routes drive.
  admin::TestRoutes m_Routes;   ///< The standard test routes over it.
  P157Routes m_P157;            ///< The measurement routes of #157.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_ROUTES_HPP_
