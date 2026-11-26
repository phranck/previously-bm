/**
 * @file pi_test_routes.hpp
 * @brief The routes only a test build has, whole: the Pi they drive and the routes over it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_ROUTES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_ROUTES_HPP_

#include "boards/raspberry-pi/admin-test/pi_test_machine.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-software/disc_store.hpp"
#include "interface/admin-test/test_routes.hpp"

#include <string_view>

namespace prvsly {

/**
 * @brief The test build's routes and the Pi they drive.
 *
 * A new kernel goes on the card through the route every build has
 * (`admin::KernelRoutes`, over `CardKernelStore` in
 * `boards/raspberry-pi/admin/card_kernel_store.hpp`).
 */
class PiTestRoutes {
public:
  /**
   * @brief The routes over this Pi.
   * @param claim_code Where the claim code the Pi shows is read (`PiTestMachine::ClaimCodeSource`).
   * @param keep_starts What keeps the start counter through the next reset (`PiTestMachine::StartsKeeper`).
   * @param discs The folder the software catalog downloads its CD images into; it outlives the routes.
   * @param disks The card and drives of the disk routes, where a fetch writes a system's disk; it outlives the routes.
   * @param password_path The admin's password file on the card (`PiTestMachine::RemovePassword()`); it outlives the routes.
   */
  PiTestRoutes(PiTestMachine::ClaimCodeSource claim_code, PiTestMachine::StartsKeeper keep_starts, admin::DiscStore &discs, admin::DiskStore &disks, std::string_view password_path);
  PiTestRoutes(const PiTestRoutes &) = delete;
  PiTestRoutes &operator=(const PiTestRoutes &) = delete;
  PiTestRoutes(PiTestRoutes &&) = delete;
  PiTestRoutes &operator=(PiTestRoutes &&) = delete;
  ~PiTestRoutes() = default;

  /**
   * @brief The set of routes, for the frame.
   * @return The routes; they live as long as this does.
   */
  [[nodiscard]] admin::Routes &Routes() { return m_Routes; }

private:
  PiTestMachine m_Machine;      ///< The Pi the routes drive.
  admin::TestRoutes m_Routes;   ///< The routes over it.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_PI_TEST_ROUTES_HPP_
