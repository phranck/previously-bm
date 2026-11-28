/**
 * @file kept_sessions_text_test.cpp
 * @brief Tests the sessions a restart keeps, as text (`kept_sessions_text.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/kept_sessions_text.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::KeptSession;
using prvsly::admin::KeptSessions;
using prvsly::admin::KeptSessionsBuffer;
using prvsly::admin::KeptSessionsText;
using prvsly::admin::kSessionBytes;
using prvsly::admin::kSessionSeconds;
using prvsly::admin::kSessionsMax;
using prvsly::admin::ReadKeptSessions;
using prvsly::admin::WriteKeptSessions;
using prvsly::test::Check;

constexpr const char *kName = "kept sessions";

/// The identifier of `Bytes(0)`.
constexpr std::string_view kFirstId = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";

/// The identifier of `Bytes(1)`.
constexpr std::string_view kSecondId = "0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20";

/// Random bytes that differ by a number: it is the first byte, the rest count up from it.
std::array<std::uint8_t, kSessionBytes> Bytes(std::uint8_t first) {
  std::array<std::uint8_t, kSessionBytes> bytes{};
  for (std::size_t index = 0; index < bytes.size(); ++index) {
    bytes.at(index) = static_cast<std::uint8_t>(first + index);
  }
  return bytes;
}

/// How many entries are used.
std::size_t Used(const KeptSessions &kept) {
  std::size_t used = 0;
  for (const KeptSession &session : kept) {
    used += session.used ? 1 : 0;
  }
  return used;
}

void TestWritten() {
  KeptSessions kept{};
  kept.at(0) = KeptSession{.used = true, .id = Bytes(0), .expires_at = 110.5};
  kept.at(3) = KeptSession{.used = true, .id = Bytes(1), .expires_at = 2000.0};
  KeptSessionsBuffer buffer{};
  const KeptSessionsText written = WriteKeptSessions(kept, 100.0, buffer);
  Check(written.text == std::string(kFirstId) + " 10\n" + std::string(kSecondId) + " 1900\n", kName, "each held session is a line: its identifier and the whole seconds it has left");
  Check(written.sessions == 2, kName, "and the text says how many it holds");
}

void TestNothingLeftNotWritten() {
  KeptSessions kept{};
  kept.at(0) = KeptSession{.used = true, .id = Bytes(0), .expires_at = 100.9};
  kept.at(1) = KeptSession{.used = true, .id = Bytes(1), .expires_at = 50.0};
  kept.at(2) = KeptSession{.used = false, .id = Bytes(2), .expires_at = 900.0};
  KeptSessionsBuffer buffer{};
  const KeptSessionsText written = WriteKeptSessions(kept, 100.0, buffer);
  Check(written.text.empty() && written.sessions == 0, kName, "a session with less than a second left, one that ran out and an unused slot get no line");
}

void TestReadBack() {
  KeptSessions kept{};
  kept.at(2) = KeptSession{.used = true, .id = Bytes(0), .expires_at = 130.0};
  kept.at(7) = KeptSession{.used = true, .id = Bytes(1), .expires_at = 160.0};
  KeptSessionsBuffer buffer{};
  const KeptSessions read = ReadKeptSessions(WriteKeptSessions(kept, 100.0, buffer).text, 5.0);
  Check(Used(read) == 2 && read.at(0).id == Bytes(0) && read.at(0).expires_at == 35.0, kName, "the next start reads each session back, its end on the new clock");
  Check(read.at(1).id == Bytes(1) && read.at(1).expires_at == 65.0, kName, "and every other, in order");
}

void TestBadLinesSkipped() {
  const std::string good = std::string(kSecondId) + " 30\n";
  const std::string text = std::string(kFirstId).substr(1) + " 30\n" +          // an identifier too short
                           "Z" + std::string(kFirstId).substr(1) + " 30\n" +    // no hex
                           std::string(kFirstId) + "30\n" +                    // no blank
                           std::string(kFirstId) + " -30\n" +                  // a sign
                           std::string(kFirstId) + " 0\n" +                    // nothing left
                           std::string(kFirstId) + " 30 more\n" +              // more after the seconds
                           std::string(kFirstId) + " 99999999999\n" +          // more than a number holds
                           "\n" + good + std::string(kFirstId) + " 30";        // the last line without its line feed
  const KeptSessions read = ReadKeptSessions(text, 0.0);
  Check(Used(read) == 1 && read.at(0).id == Bytes(1) && read.at(0).expires_at == 30.0, kName, "a line that is anything else gives no session, and the good one among them still counts");
}

void TestCapped() {
  const KeptSessions read = ReadKeptSessions(std::string(kFirstId) + " 99999999\n", 10.0);
  Check(read.at(0).used && read.at(0).expires_at == 10.0 + kSessionSeconds, kName, "no session lasts longer than a session does");
}

void TestNoMoreThanATable() {
  std::string text;
  for (std::uint8_t number = 0; number < kSessionsMax + 4; ++number) {
    KeptSessions one{};
    one.at(0) = KeptSession{.used = true, .id = Bytes(number), .expires_at = 100.0};
    KeptSessionsBuffer buffer{};
    text += WriteKeptSessions(one, 0.0, buffer).text;
  }
  const KeptSessions read = ReadKeptSessions(text, 0.0);
  Check(Used(read) == kSessionsMax && read.at(kSessionsMax - 1).id == Bytes(kSessionsMax - 1), kName, "no more than a table of sessions is read, the first lines first");
}

void TestFullTableFits() {
  KeptSessions kept{};
  for (std::uint8_t number = 0; number < kSessionsMax; ++number) {
    kept.at(number) = KeptSession{.used = true, .id = Bytes(number), .expires_at = 1.0e12};
  }
  KeptSessionsBuffer buffer{};
  const KeptSessionsText written = WriteKeptSessions(kept, 0.0, buffer);
  Check(written.sessions == kSessionsMax, kName, "a full table with the longest lifetimes fits the text");
}

}  // namespace

int main() {
  TestWritten();
  TestNothingLeftNotWritten();
  TestReadBack();
  TestBadLinesSkipped();
  TestCapped();
  TestNoMoreThanATable();
  TestFullTableFits();
  return prvsly::test::Finish();
}
