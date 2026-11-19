/**
 * @file pi_test_routes.cpp
 * @brief The routes only a test build has, whole: see `pi_test_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-test/pi_test_routes.hpp"

#include "interface/admin-http/request_head.hpp"

namespace prvsly {

PiTestRoutes::PiTestRoutes(PiTestMachine::ClaimCodeSource claim_code) : m_Machine(claim_code), m_Routes(m_Machine) {}

admin::RouteAccess PiTestRoutes::AccessOf(http::Method method, std::string_view path) const {
  const admin::RouteAccess measured = m_P157.AccessOf(method, path);
  return measured != admin::RouteAccess::kNone ? measured : m_Routes.AccessOf(method, path);
}

void PiTestRoutes::Handle(const admin::Request &request, admin::Answer &answer) {
  if (m_P157.AccessOf(request.head->method, request.head->path) != admin::RouteAccess::kNone) {
    m_P157.Handle(request, answer);
    return;
  }
  m_Routes.Handle(request, answer);
}

}  // namespace prvsly
