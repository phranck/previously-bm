/**
 * @file admin_password.cpp
 * @brief The check of the two admin password entries: see `admin_password.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/admin_password.hpp"

#include "interface/admin-access/password.hpp"

namespace prvsly::f12 {

AdminPasswordProblem ValidateAdminPassword(std::string_view typed, std::string_view repeated) {
  if (typed != repeated) {
    return AdminPasswordProblem::kMismatch;
  }
  return admin::Acceptable(typed) ? AdminPasswordProblem::kNone : AdminPasswordProblem::kUnacceptable;
}

}  // namespace prvsly::f12
