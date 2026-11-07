/**
 * @file password_host.cpp
 * @brief The F12 admin password host calls on the Pi.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/admin.h"

#include "interface/admin-access/password_request.hpp"

extern "C" int prvsly_admin_password_set(const char *text, unsigned length) {
  if (text == nullptr) {
    return 0;
  }
  return prvsly::admin::QueuePasswordRequest({text, length}) ? 1 : 0;
}

extern "C" enum prvsly_admin_password_status prvsly_admin_password_poll(void) {
  using prvsly::admin::PasswordRequestState;
  switch (prvsly::admin::ConsumePasswordRequestState()) {
    case PasswordRequestState::kIdle:
      return PRVSLY_ADMIN_PASSWORD_IDLE;
    case PasswordRequestState::kBusy:
      return PRVSLY_ADMIN_PASSWORD_BUSY;
    case PasswordRequestState::kChanged:
      return PRVSLY_ADMIN_PASSWORD_CHANGED;
    case PasswordRequestState::kFailed:
      return PRVSLY_ADMIN_PASSWORD_FAILED;
    case PasswordRequestState::kUnavailable:
      return PRVSLY_ADMIN_PASSWORD_UNAVAILABLE;
  }
  return PRVSLY_ADMIN_PASSWORD_UNAVAILABLE;
}
