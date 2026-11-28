/**
 * @file sessions_test.cpp
 * @brief Tests which browsers are signed in (`sessions.hpp`).
 *
 * The cases of the Python service's `test_password.py` for sessions, with a
 * clock the test sets, plus the table that holds sixteen and no more.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/sessions.hpp"

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::KeptSessions;
using prvsly::admin::kSessionBytes;
using prvsly::admin::kSessionIdChars;
using prvsly::admin::kSessionsMax;
using prvsly::admin::SessionId;
using prvsly::admin::Sessions;
using prvsly::test::Check;

constexpr const char *kName = "sessions";

/// The identifier as text.
std::string_view Text(const SessionId &identifier) { return {identifier.data(), identifier.size()}; }

/// Random bytes that differ by a number: it is the first byte, the rest count up from it.
std::array<std::uint8_t, kSessionBytes> Random(std::uint8_t first) {
  std::array<std::uint8_t, kSessionBytes> bytes{};
  for (std::size_t index = 0; index < bytes.size(); ++index) {
    bytes.at(index) = static_cast<std::uint8_t>(first + index);
  }
  return bytes;
}

void TestHeld() {
  Sessions sessions;
  const SessionId identifier = sessions.Open(Random(0), 100.0);
  Check(identifier.size() == kSessionIdChars && identifier.size() == 64, kName, "an identifier is 64 characters");
  Check(Text(identifier) == "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", kName, "it is the random bytes as lower-case hex");
  Check(sessions.Holds(Text(identifier), 100.0), kName, "a session that was opened is held");
}

void TestNothingElse() {
  Sessions sessions;
  const SessionId identifier = sessions.Open(Random(0), 0.0);
  std::string upper(Text(identifier));
  upper.at(63) = 'F';
  std::string too_short(Text(identifier).substr(1));
  std::string too_long = std::string(Text(identifier)) + "0";
  std::string almost(Text(identifier));
  almost.at(0) = '1';
  Check(!sessions.Holds("not a session", 0.0) && !sessions.Holds("", 0.0), kName, "nothing else is held");
  Check(!sessions.Holds(upper, 0.0) && !sessions.Holds(too_short, 0.0) && !sessions.Holds(too_long, 0.0) && !sessions.Holds(almost, 0.0), kName,
        "an identifier of 63 or 65 characters, in upper case or one character off is not held");
}

void TestDiffer() {
  Sessions sessions;
  std::set<std::string> seen;
  for (std::uint8_t number = 0; number < kSessionsMax; ++number) {
    seen.insert(std::string(Text(sessions.Open(Random(number), 0.0))));
  }
  Check(seen.size() == kSessionsMax, kName, "different random bytes give different sessions");
}

void TestRunsOut() {
  Sessions sessions(10.0);
  const SessionId identifier = sessions.Open(Random(0), 100.0);
  Check(sessions.Holds(Text(identifier), 109.9), kName, "a session is held until its time is up");
  Check(!sessions.Holds(Text(identifier), 110.0), kName, "and is not held from then on");
  Check(!sessions.Holds(Text(identifier), 100.0), kName, "an expired session stays gone, also for an earlier time");
  Sessions never(-1.0);
  Check(!never.Holds(Text(never.Open(Random(0), 5.0)), 5.0), kName, "a session that lasts for less than no time is never held");
}

void TestEnded() {
  Sessions sessions;
  const SessionId one = sessions.Open(Random(0), 0.0);
  const SessionId other = sessions.Open(Random(1), 0.0);
  sessions.Forget(Text(one));
  Check(!sessions.Holds(Text(one), 0.0) && sessions.Holds(Text(other), 0.0), kName, "a session can be ended and the others stay");
  sessions.Forget("not a session");
  sessions.Forget("");
  Check(sessions.Holds(Text(other), 0.0), kName, "ending what is no session ends nothing");
  const SessionId third = sessions.Open(Random(2), 0.0);
  sessions.ForgetThemAll();
  Check(!sessions.Holds(Text(other), 0.0) && !sessions.Holds(Text(third), 0.0), kName, "a new password ends every session");
}

void TestTableFull() {
  Sessions sessions;
  std::array<SessionId, kSessionsMax> opened{};
  for (std::uint8_t number = 0; number < kSessionsMax; ++number) {
    opened.at(number) = sessions.Open(Random(number), static_cast<double>(number));
  }
  Check(sessions.Holds(Text(opened.at(0)), 100.0), kName, "sixteen sessions are held, and the first is used last");
  const SessionId newest = sessions.Open(Random(200), 101.0);
  Check(sessions.Holds(Text(newest), 101.0), kName, "a seventeenth is held");
  Check(!sessions.Holds(Text(opened.at(1)), 102.0), kName, "the one used least recently makes room");
  bool others_held = sessions.Holds(Text(opened.at(0)), 102.0);
  for (std::uint8_t number = 2; number < kSessionsMax; ++number) {
    others_held = others_held && sessions.Holds(Text(opened.at(number)), 102.0);
  }
  Check(others_held, kName, "and the fifteen others still are");
}

void TestExpiredMakesRoomFirst() {
  Sessions sessions(10.0);
  const SessionId expired = sessions.Open(Random(0), 0.0);
  const SessionId live = sessions.Open(Random(1), 5.0);
  Check(sessions.Holds(Text(expired), 9.0), kName, "the first is used at 9, so it is not the one used least recently");
  std::array<SessionId, kSessionsMax> others{};
  for (std::uint8_t number = 2; number < kSessionsMax; ++number) {
    others.at(number) = sessions.Open(Random(number), 11.0);
  }
  const SessionId newest = sessions.Open(Random(200), 12.0);
  bool kept = sessions.Holds(Text(live), 12.5);
  for (std::uint8_t number = 2; number < kSessionsMax; ++number) {
    kept = kept && sessions.Holds(Text(others.at(number)), 12.5);
  }
  Check(sessions.Holds(Text(newest), 12.5) && kept, kName, "a session that has run out makes room before a live one that was used less recently does");
}

void TestUnusedSlotIsNoSession() {
  Sessions sessions;
  const std::string zeros(kSessionIdChars, '0');
  Check(!sessions.Holds(zeros, -5.0), kName, "an empty slot is no session, whatever the clock says");
}

void TestKeptAcrossARestart() {
  Sessions before(10.0);
  const SessionId one = before.Open(Random(0), 100.0);
  const SessionId other = before.Open(Random(1), 104.0);
  const KeptSessions kept = before.Kept();
  Check(kept.at(0).used && kept.at(0).id == Random(0) && kept.at(0).expires_at == 110.0, kName, "a kept session has its bytes and the clock at which it runs out");
  Check(kept.at(1).used && kept.at(1).expires_at == 114.0 && !kept.at(2).used, kName, "every held session is kept, and an empty slot keeps none");
  Sessions after(10.0);
  after.Restore(kept, 105.0);
  Check(after.Holds(Text(one), 109.9) && !after.Holds(Text(one), 110.0), kName, "a restored session is held until the time it had left is up");
  Check(after.Holds(Text(other), 113.0), kName, "and so is every other");
}

void TestRestoredNoLongerThanASession() {
  Sessions before;
  const SessionId identifier = before.Open(Random(0), 0.0);
  KeptSessions kept = before.Kept();
  kept.at(0).expires_at = 1.0e12;
  Sessions after(10.0);
  after.Restore(kept, 50.0);
  Check(after.Holds(Text(identifier), 59.0) && !after.Holds(Text(identifier), 60.0), kName, "a restored session is held no longer than the table holds a new one");
}

void TestExpiredNotRestored() {
  Sessions before(10.0);
  const SessionId identifier = before.Open(Random(0), 0.0);
  Sessions after(10.0);
  after.Restore(before.Kept(), 10.0);
  Check(!after.Kept().at(0).used, kName, "a session that ran out by the restore takes no slot");
  Check(!after.Holds(Text(identifier), 10.0), kName, "and is not held again");
}

void TestForgottenNotKept() {
  Sessions sessions;
  const SessionId identifier = sessions.Open(Random(0), 0.0);
  sessions.Forget(Text(identifier));
  Check(!sessions.Kept().at(0).used, kName, "an ended session is not kept");
}

}  // namespace

int main() {
  TestHeld();
  TestNothingElse();
  TestDiffer();
  TestRunsOut();
  TestEnded();
  TestTableFull();
  TestExpiredMakesRoomFirst();
  TestUnusedSlotIsNoSession();
  TestKeptAcrossARestart();
  TestRestoredNoLongerThanASession();
  TestExpiredNotRestored();
  TestForgottenNotKept();
  return prvsly::test::Finish();
}
