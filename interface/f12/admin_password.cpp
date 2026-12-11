/**
 * @file admin_password.cpp
 * @brief The check of the two admin password entries: see `admin_password.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/admin_password.hpp"

#include "core/text/utf8.hpp"
#include "interface/admin-access/password.hpp"

namespace prvsly::f12 {

AdminPasswordProblem ValidateAdminPassword(std::string_view typed, std::string_view repeated) {
  if (typed != repeated) {
    return AdminPasswordProblem::kMismatch;
  }
  return admin::Acceptable(typed) ? AdminPasswordProblem::kNone : AdminPasswordProblem::kUnacceptable;
}

bool AdminPasswordsLongEnough(std::string_view typed, std::string_view repeated) {
  return CountCodePoints(typed) >= admin::kPasswordShortest && CountCodePoints(repeated) >= admin::kPasswordShortest;
}

}  // namespace prvsly::f12
