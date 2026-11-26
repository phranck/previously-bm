/**
 * @file pi_test_routes.cpp
 * @brief The routes only a test build has, whole: see `pi_test_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-test/pi_test_routes.hpp"

namespace prvsly {

PiTestRoutes::PiTestRoutes(PiTestMachine::ClaimCodeSource claim_code, admin::DiscStore &discs, admin::DiskStore &disks, std::string_view password_path)
    : m_Machine(claim_code, discs, disks, password_path), m_Routes(m_Machine) {}

}  // namespace prvsly
