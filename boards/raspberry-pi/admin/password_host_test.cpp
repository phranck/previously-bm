/**
 * @file password_host_test.cpp
 * @brief Tests the Pi's answer to `host/admin.h`'s password calls
 *        (`password_host.cpp`) over the admin's request queue
 *        (`interface/admin-access/password_request.hpp`): what the Control Board
 *        is told before the admin runs, while a request waits, and once the
 *        admin has changed the password or failed to.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/admin.h"

#include "core/testing/check.hpp"
#include "interface/admin-access/password_request.hpp"

#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

/// The name every check of this test reports under.
constexpr const char *kName = "pi admin password host";
/// The password every request carries.
constexpr std::string_view kGood = "a good password";

/**
 * @brief Hands a text to the admin as the Control Board does.
 * @param text The text.
 * @return What `prvsly_admin_password_set()` returns.
 */
int Set(std::string_view text) { return prvsly_admin_password_set(text.data(), static_cast<unsigned>(text.size())); }

/**
 * @brief A setter that succeeds, as the admin's does once the card holds the new hash.
 * @return `true`.
 */
bool Succeeds(std::string_view /*typed*/, void * /*context*/) { return true; }

/**
 * @brief A setter that fails, as the admin's does where the card took no hash.
 * @return `false`.
 */
bool Fails(std::string_view /*typed*/, void * /*context*/) { return false; }

/** @brief Before an admin listens, nothing is taken and the menu hears it is unavailable. */
void TestUnavailable() {
  prvsly::admin::ResetPasswordRequests();
  Check(Set(kGood) == 0 && prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_UNAVAILABLE, kName,
        "without a running admin the request is refused and the menu hears the admin is unavailable");
  prvsly::admin::PublishPasswordRequestAvailability(true);
  Check(prvsly_admin_password_set(nullptr, 0) == 0 && prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_IDLE, kName,
        "no text is refused, and a running admin without a request is idle");
  const std::string too_long(prvsly::admin::kPasswordBytesMax + 1, 'x');
  Check(Set(too_long) == 0 && prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_IDLE, kName,
        "more bytes than a password takes are refused");
}

/** @brief A request waits, then its result is told once. */
void TestRequest() {
  prvsly::admin::ResetPasswordRequests();
  prvsly::admin::PublishPasswordRequestAvailability(true);
  Check(Set(kGood) == 1 && prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_BUSY && Set(kGood) == 0, kName,
        "a request is taken, waits for the admin, and a second one is refused meanwhile");
  prvsly::admin::RunPasswordRequest(Succeeds, nullptr);
  Check(prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_CHANGED && prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_IDLE,
        kName, "a changed password is told once, then the request is idle");
  Check(Set(kGood) == 1, kName, "and the next request is taken");
  prvsly::admin::RunPasswordRequest(Fails, nullptr);
  Check(prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_FAILED && prvsly_admin_password_poll() == PRVSLY_ADMIN_PASSWORD_IDLE,
        kName, "a password the admin could not set is told once as failed");
}

}  // namespace

int main() {
  TestUnavailable();
  TestRequest();
  return prvsly::test::Finish();
}
