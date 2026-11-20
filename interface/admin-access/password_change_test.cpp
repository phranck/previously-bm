/**
 * @file password_change_test.cpp
 * @brief Tests the shared password change (`password_change.hpp`).
 *
 * Each failure has to leave the old hash and every session as they were, and
 * only a stored hash may sign the browsers out.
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
using prvsly::admin::PasswordChangeFailure;
using prvsly::admin::PasswordState;
using prvsly::admin::SessionId;
using prvsly::admin::Sessions;
using prvsly::admin::kSessionBytes;
using prvsly::test::Check;

/// The name every check of this test reports under.
constexpr const char *kName = "password change";
/// The password the stored line below holds.
constexpr std::string_view kGood = "a good password";
/// Another acceptable password, which a failed change must not store.
constexpr std::string_view kSecond = "the second one";
/// A password too short to be acceptable.
constexpr std::string_view kTooShort = "short";
/// A line written by Python's `hashlib.scrypt` for `kGood` and a salt of bytes `0` to `15`, as `FixedRandom` draws it.
constexpr std::string_view kPythonLine =
    "scrypt$16384$8$1$000102030405060708090a0b0c0d0e0f$f7cd1f898d6610ebef140334a6cc4353b7f403c284d5248bf7ee8ee1c1e78574";
/// The byte every random byte of the test's session is.
constexpr std::uint8_t kSessionByte = 0x2AU;
/// The clock, in seconds, at which the test's session opens.
constexpr double kOpenedAt = 1.0;
/// The clock, in seconds, at which a test asks whether the session is still held, long before it runs out.
constexpr double kAskedAt = 2.0;

/** @brief A source of predictable random bytes that can fail on request. */
struct FixedRandom {
  /**
   * @brief Fills the output with bytes counting up from `0` while `works` holds.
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
 * @brief Working memory for the real scrypt implementation at the shipped cost.
 * @return A vector of the required size, reused between tests.
 */
std::vector<std::uint8_t> &Workspace() {
  static std::vector<std::uint8_t> workspace(prvsly::crypto::ScryptWorkspaceBytes({}));
  return workspace;
}

/**
 * @brief Opens one real session at `kOpenedAt`.
 * @param sessions The table to open it in.
 * @return Its identifier.
 */
SessionId OpenSession(Sessions &sessions) {
  std::array<std::uint8_t, kSessionBytes> random{};
  random.fill(kSessionByte);
  return sessions.Open(random, kOpenedAt);
}

/**
 * @brief Whether a session is still held at `kAskedAt`.
 * @param sessions The table.
 * @param session The session's identifier.
 * @return `true` if the table holds it.
 */
bool Held(Sessions &sessions, const SessionId &session) { return sessions.Holds({session.data(), session.size()}, kAskedAt); }

/** @brief A valid password is stored with a fresh salt and signs every browser out. */
void TestSuccess() {
  MemoryPasswordFile file;
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random;
  PasswordChangeFailure failure = PasswordChangeFailure::kInvalid;
  Check(ChangePassword(password, sessions, random, kGood, &failure) && failure == PasswordChangeFailure::kNone &&
            file.Content() == kPythonLine && password.State() == PasswordState::kClaimed && password.Matches(kGood),
        kName, "a valid password is salted, hashed and kept without a failure reason");
  Check(!Held(sessions, session), kName, "a successful change invalidates the existing session");
}

/** @brief An unacceptable password draws no salt and changes nothing. */
void TestInvalidInput() {
  MemoryPasswordFile file;
  file.Put(kPythonLine);
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random;
  PasswordChangeFailure failure = PasswordChangeFailure::kNone;
  Check(!ChangePassword(password, sessions, random, kTooShort, &failure) && failure == PasswordChangeFailure::kInvalid && random.calls == 0 &&
            file.Content() == kPythonLine && password.Matches(kGood),
        kName, "invalid input keeps the old hash without drawing randomness");
  Check(Held(sessions, session), kName, "invalid input keeps the existing session");
}

/** @brief A source of randomness that fails changes nothing. */
void TestRandomFailure() {
  MemoryPasswordFile file;
  file.Put(kPythonLine);
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random{.works = false};
  PasswordChangeFailure failure = PasswordChangeFailure::kNone;
  Check(!ChangePassword(password, sessions, random, kSecond, &failure) && failure == PasswordChangeFailure::kRandom &&
            file.Content() == kPythonLine && password.Matches(kGood),
        kName, "a failed random draw keeps the old hash");
  Check(Held(sessions, session), kName, "a failed random draw keeps the existing session");
}

/** @brief A file that cannot be replaced changes nothing. */
void TestWriteFailure() {
  MemoryPasswordFile file;
  file.Put(kPythonLine);
  file.SetFailingToReplace(true);
  Password password(file, Workspace(), nullptr);
  Sessions sessions;
  const SessionId session = OpenSession(sessions);
  FixedRandom random;
  PasswordChangeFailure failure = PasswordChangeFailure::kNone;
  Check(!ChangePassword(password, sessions, random, kSecond, &failure) && failure == PasswordChangeFailure::kWrite &&
            file.Content() == kPythonLine,
        kName, "a failed write keeps the old hash");
  Check(Held(sessions, session), kName, "a failed write keeps the existing session");
}

}  // namespace

int main() {
  TestSuccess();
  TestInvalidInput();
  TestRandomFailure();
  TestWriteFailure();
  return prvsly::test::Finish();
}
