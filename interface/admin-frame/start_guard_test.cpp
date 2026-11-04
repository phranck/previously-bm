/**
 * @file start_guard_test.cpp
 * @brief Tests the start decision and the count's file text (`start_guard.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/start_guard.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"
#include "interface/admin-frame/memory_starts_file.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::HeldOffByStarts;
using prvsly::admin::kStartsAfterProof;
using prvsly::admin::MemoryStartsFile;
using prvsly::admin::OffBootProven;
using prvsly::admin::kProofSeconds;
using prvsly::admin::kStartsLimit;
using prvsly::admin::kStartsTextBytesMax;
using prvsly::admin::ProofReached;
using prvsly::admin::ResetAdminStarts;
using prvsly::admin::StartAdmin;
using prvsly::admin::StartsAfterStart;
using prvsly::admin::StartsRead;
using prvsly::admin::StartsText;
using prvsly::test::Check;

constexpr const char *kName = "start guard";
constexpr unsigned kBelowTheLimit = kStartsLimit - 1;
constexpr unsigned kFarAboveTheLimit = 4000;
constexpr unsigned kLargest = std::numeric_limits<unsigned>::max();
constexpr std::uint64_t kManyAnswers = 1000;
constexpr std::string_view kLargestText = "starts=4294967295\n";
constexpr std::string_view kBeyondLargestText = "starts=4294967296";

void TestTheDecision() {
  Check(!StartAdmin(false, 0), kName, "the setting off keeps the admin off");
  Check(StartAdmin(true, 0), kName, "the setting on and no count starts it");
  Check(StartAdmin(true, kBelowTheLimit), kName, "a count below the limit still starts it");
  Check(!StartAdmin(true, kStartsLimit), kName, "a count at the limit keeps it off");
  Check(!StartAdmin(true, kFarAboveTheLimit), kName, "so does one above it");
  Check(!StartAdmin(false, kStartsLimit), kName, "the setting off keeps it off whatever the count");
  Check(StartAdmin(PRVSLY_SETTING_ADMIN_DEFAULT, StartsRead(std::nullopt)), kName, "a card with neither the setting nor a count starts the admin");
}

/** @brief Whether the count is what keeps the admin off. */
void TestHeldOffByTheCount() {
  Check(HeldOffByStarts(true, kStartsLimit) && HeldOffByStarts(true, kFarAboveTheLimit), kName,
        "the setting on and a count at the limit or above: the count keeps the admin off");
  Check(!HeldOffByStarts(true, 0) && !HeldOffByStarts(true, kBelowTheLimit), kName, "a count below the limit keeps nothing off");
  Check(!HeldOffByStarts(false, kStartsLimit), kName, "the setting off keeps the admin off, not the count");
}

void TestProof() {
  Check(!ProofReached(0, kProofSeconds), kName, "a long run without an answer proves nothing");
  Check(!ProofReached(1, kProofSeconds - 1.0), kName, "an answer before the time is up proves nothing");
  Check(ProofReached(1, kProofSeconds), kName, "an answer and the full time prove the admin");
  Check(ProofReached(kManyAnswers, kProofSeconds + 1.0), kName, "more of both prove it as well");
}

void TestTheCountAfterAStart() {
  Check(StartsAfterStart(0) == 1 && StartsAfterStart(kBelowTheLimit) == kStartsLimit, kName, "a start raises the count by one");
  Check(StartsAfterStart(kLargest) == kLargest, kName, "the largest count stays the largest");
  Check(kStartsAfterProof == 0, kName, "proof sets the count to none");
}

void TestTheLimitIsReachedByStartsWithoutProof() {
  unsigned starts = StartsRead(std::nullopt);
  unsigned started = 0;
  while (StartAdmin(true, starts)) {
    starts = StartsAfterStart(starts);
    ++started;
  }
  Check(started == kStartsLimit, kName, "from no file the admin starts as often as the limit says, then stays off");
}

void TestReadingAFile() {
  Check(StartsRead(std::nullopt) == 0, kName, "a missing file reads as none");
  Check(StartsRead("starts=0\n") == 0 && StartsRead("starts=1\n") == 1 && StartsRead("starts=2\n") == 2, kName, "a count is read");
  Check(StartsRead("  starts=1 \r\n\n") == 1, kName, "also with blanks and line ends around it");
  Check(StartsRead("starts=1") == 1, kName, "also without a line end");
  Check(StartsRead(kLargestText) == kLargest, kName, "the largest count reads");
}

void TestADamagedFileKeepsTheAdminOff() {
  const std::array<std::string_view, 9> damaged = {"",          "\n",     "starts",   "starts=", "starts=x",
                                                   "starts=-1", "starts=1 2", "count=1", kBeyondLargestText};
  for (const std::string_view text : damaged) {
    Check(StartsRead(text) == kStartsLimit && !StartAdmin(true, StartsRead(text)), kName, "a text that is not a count keeps the admin off");
  }
}

void TestTheResetWritesNoStarts() {
  MemoryStartsFile file;
  file.written = "starts=2\n";
  Check(ResetAdminStarts(file) && file.written == "starts=0\n", kName, "the reset writes starts=0, so the admin starts again");
  Check(StartAdmin(true, StartsRead(file.written)), kName, "which the next start reads as a count that starts it");
  MemoryStartsFile stuck;
  stuck.refuses = true;
  Check(!ResetAdminStarts(stuck), kName, "a file that cannot be written fails the reset");
}

void TestABootWithTheAdminOffClearsTheCountAfterItsTime() {
  MemoryStartsFile file;
  file.written = "starts=2\n";
  Check(!file.Boot(), kName, "a count at the limit keeps the admin off at this boot");
  Check(!OffBootProven(kProofSeconds - 1.0), kName, "before its time is up the boot with the admin off clears nothing");
  Check(OffBootProven(kProofSeconds), kName, "once the Pi has run that long, the boot with the admin off has proven the Pi starts");
  Check(ResetAdminStarts(file) && file.Boot(), kName, "and the count it then clears starts the admin at the next boot");
}

void TestTheFileText() {
  std::array<char, kStartsTextBytesMax> room{};
  Check(StartsText(0, room) == "starts=0\n" && StartsText(2, room) == "starts=2\n", kName, "the text is the key, the count and a line end");
  Check(StartsText(kLargest, room) == kLargestText, kName, "the largest count fits the room that is promised");
  for (const unsigned starts : {0U, 1U, kStartsLimit, kLargest}) {
    Check(StartsRead(StartsText(starts, room)) == starts, kName, "what is written reads back as the same count");
  }
  std::array<char, 3> small{};
  Check(StartsText(0, small).empty(), kName, "a room that is too small gives no text");
}

}  // namespace

int main() {
  TestTheDecision();
  TestHeldOffByTheCount();
  TestProof();
  TestTheCountAfterAStart();
  TestTheLimitIsReachedByStartsWithoutProof();
  TestReadingAFile();
  TestADamagedFileKeepsTheAdminOff();
  TestTheFileText();
  TestTheResetWritesNoStarts();
  TestABootWithTheAdminOffClearsTheCountAfterItsTime();
  return prvsly::test::Finish();
}
