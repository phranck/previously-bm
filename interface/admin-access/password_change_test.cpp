/**
 * @file password_change_test.cpp
 * @brief Tests the shared password change (`password_change.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/memory_password_file.hpp"
#include "interface/admin-access/password_change.hpp"
#include "interface/admin-access/sessions.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::ChangePassword;
using prvsly::admin::MemoryPasswordFile;
using prvsly::admin::Password;
using prvsly::admin::PasswordState;
using prvsly::admin::SessionId;
using prvsly::admin::Sessions;
using prvsly::admin::kSessionBytes;
using prvsly::test::Check;

constexpr const char *kName = "password change";
constexpr std::string_view kGood = "a good password";
constexpr std::string_view kPythonLine =
    "scrypt$16384$8$1$000102030405060708090a0b0c0d0e0f$f7cd1f898d6610ebef140334a6cc4353b7f403c284d5248bf7ee8ee1c1e78574";

/** @brief A source of predictable random bytes that can fail on request. */
struct FixedRandom {
  /**
   * @brief Fills the output with an ascending sequence while `works` holds.
   * @param out Where the bytes go.
   * @return `works`.
   */
  [[nodiscard]] bool FillRandom(std::span<std::uint8_t> out) {
    ++calls;
    if (!works) {
      return false;
    }
    std::uint8_t value = 0;
    for (std::uint8_t &byte : out) {
      byte = value++;
    }
    return true;
  }

  bool works = true;  ///< Whether the draw succeeds; `true` by default.
  int calls = 0;      ///< How many draws were attempted; `0` by default.
};

/**
 * @brief Working memory for the real scrypt implementation.
 * @return A vector of the required size, reused between tests.
 */
std::vector<std::uint8_t> &Workspace() {
  static std::vector<std::uint8_t> workspace(prvsly::crypto::ScryptWorkspaceBytes({}));
  return workspace;
}

/**
 * @brief Opens one real session.
 * @param sessions The table to open it in.
 * @return Its identifier.
 */
SessionId OpenSession(Sessions &sessions) {
  std::array<std::uint8_t, kSessionBytes> random{};
  random.fill(0x2AU);
  return sessions.Open(random, 1.0);
}

void TestSuccess() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random;
  prvsly::admin::PasswordChangeFailure failure = prvsly::admin::PasswordChangeFailure::kInvalid;
  Check(ChangePassword(password, sessions, random, kGood, &failure) && failure == prvsly::admin::PasswordChangeFailure::kNone &&
            file.Content() == kPythonLine && password.State() == PasswordState::kClaimed && password.Matches(kGood),
        kName, "a valid password is salted, hashed and kept without a failure reason");
  Check(!sessions.Holds({session.data(), session.size()}, 2.0), kName, "a successful change invalidates the existing session");
}

void TestInvalidInput() {
  MemoryPasswordFile file;
  file.Put(kPythonLine);
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random;
  prvsly::admin::PasswordChangeFailure failure = prvsly::admin::PasswordChangeFailure::kNone;
  Check(!ChangePassword(password, sessions, random, "short", &failure) && failure == prvsly::admin::PasswordChangeFailure::kInvalid &&
            random.calls == 0 && file.Content() == kPythonLine && password.Matches(kGood),
        kName, "invalid input keeps the old hash without drawing randomness");
  Check(sessions.Holds({session.data(), session.size()}, 2.0), kName, "invalid input keeps the existing session");
}

void TestRandomFailure() {
  MemoryPasswordFile file;
  file.Put(kPythonLine);
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random{.works = false};
  prvsly::admin::PasswordChangeFailure failure = prvsly::admin::PasswordChangeFailure::kNone;
  Check(!ChangePassword(password, sessions, random, "the second one", &failure) &&
            failure == prvsly::admin::PasswordChangeFailure::kRandom && file.Content() == kPythonLine && password.Matches(kGood),
        kName, "a failed random draw keeps the old hash");
  Check(sessions.Holds({session.data(), session.size()}, 2.0), kName, "a failed random draw keeps the existing session");
}

void TestWriteFailure() {
  MemoryPasswordFile file;
  file.Put(kPythonLine);
  file.SetFailingToReplace(true);
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random;
  prvsly::admin::PasswordChangeFailure failure = prvsly::admin::PasswordChangeFailure::kNone;
  Check(!ChangePassword(password, sessions, random, "the second one", &failure) &&
            failure == prvsly::admin::PasswordChangeFailure::kWrite && file.Content() == kPythonLine,
        kName, "a failed write keeps the old hash");
  Check(sessions.Holds({session.data(), session.size()}, 2.0), kName, "a failed write keeps the existing session");
}

}  // namespace

int main() {
  TestSuccess();
  TestInvalidInput();
  TestRandomFailure();
  TestWriteFailure();
  return prvsly::test::Finish();
}
