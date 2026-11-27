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
using prvsly::admin::ResetAdminStarts;
using prvsly::admin::SpanStep;
using prvsly::admin::StartAdmin;
using prvsly::admin::StartProof;
using prvsly::admin::StartsAfterStart;
using prvsly::admin::StartsRead;
using prvsly::admin::StartsText;
using prvsly::test::Check;

constexpr const char *kName = "start guard";
constexpr unsigned kBelowTheLimit = kStartsLimit - 1;
constexpr unsigned kFarAboveTheLimit = 4000;
constexpr unsigned kLargest = std::numeric_limits<unsigned>::max();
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

/// When a request arrives in the tests that have it come after the start's span: `400` seconds after the start.
constexpr double kLateRequestSeconds = kProofSeconds + 100.0;
/// When a request arrives in the tests that have it come during the start's span: `10` seconds after the start.
constexpr double kEarlyRequestSeconds = 10.0;
/// A second short of a span's end.
constexpr double kSecondShort = 1.0;
/// The time between the steps of a run in `RunUntilThePlug()`: `1` second.
constexpr double kStepSeconds = 1.0;

/**
 * @brief Boots @p file as the kernel does and runs the admin until @p seconds_up, with a request at @p request_at if there is one, then ends the run at the plug.
 * @return Whether the admin started at that boot.
 */
bool RunUntilThePlug(MemoryStartsFile &file, double seconds_up, std::optional<double> request_at = std::nullopt) {
  const unsigned read = file.Read();
  if (!file.Boot()) {
    return false;
  }
  StartProof proof(file, read);
  bool asked = false;
  for (double now = 0.0; now <= seconds_up; now += kStepSeconds) {
    if (request_at && !asked && now >= *request_at) {
      asked = true;
      static_cast<void>(proof.Arrives());
    }
    static_cast<void>(proof.Step(now));
  }
  return true;
}

void TestAStartNobodyAsksIsProven() {
  MemoryStartsFile file;
  file.Boot();
  StartProof proof(file, 0);
  Check(proof.Step(kProofSeconds - kSecondShort) == SpanStep::kNothing && file.written == "starts=1\n", kName, "before its time is up a start stays counted");
  Check(proof.Step(kProofSeconds) == SpanStep::kStartProven && file.written == "starts=0\n", kName, "a start nobody asks anything is proven once the admin has run its time");
  MemoryStartsFile plugged;
  bool every = true;
  for (unsigned run = 0; run <= kStartsLimit; ++run) {
    every = RunUntilThePlug(plugged, kProofSeconds) && every;
  }
  Check(every && plugged.Boot(), kName, "so starts ended at the plug without any request keep the admin at every start");
}

void TestALateFirstRequestOpensASpan() {
  MemoryStartsFile file;
  file.written = "starts=1\n";
  const unsigned read = file.Read();
  file.Boot();
  StartProof proof(file, read);
  static_cast<void>(proof.Step(kProofSeconds));
  Check(file.written == "starts=0\n", kName, "the start is proven first");
  Check(proof.Arrives() && file.written == "starts=2\n", kName, "the first request after it counts like a start, on the count read at the start");
  Check(proof.Arrives() && file.written == "starts=2\n", kName, "a second request counts nothing");
  static_cast<void>(proof.Step(kLateRequestSeconds));
  Check(proof.Step(kLateRequestSeconds + kProofSeconds - kSecondShort) == SpanStep::kNothing && file.written == "starts=2\n", kName, "before the request's time is up the count stays");
  Check(proof.Step(kLateRequestSeconds + kProofSeconds) == SpanStep::kRequestProven && file.written == "starts=0\n", kName, "once it is up the count goes back to none");
}

void TestAnEarlyFirstRequestKeepsTheStartsCount() {
  MemoryStartsFile file;
  file.Boot();
  StartProof proof(file, 0);
  static_cast<void>(proof.Step(kEarlyRequestSeconds));
  Check(proof.Arrives() && file.written == "starts=1\n", kName, "a request during the start's span writes nothing, the start's count stands for it");
  static_cast<void>(proof.Step(kEarlyRequestSeconds));
  Check(proof.Step(kProofSeconds) == SpanStep::kNothing && file.written == "starts=1\n", kName, "and the start is not proven while the request's span runs");
  Check(proof.Step(kEarlyRequestSeconds + kProofSeconds) == SpanStep::kRequestProven && file.written == "starts=0\n", kName, "the end of the request's span proves both");
}

void TestAnAdminThatFailsStillStaysOff() {
  MemoryStartsFile at_start;
  Check(RunUntilThePlug(at_start, kProofSeconds - kSecondShort) && RunUntilThePlug(at_start, kProofSeconds - kSecondShort) && !at_start.Boot(), kName,
        "two starts the admin did not survive leave it off");
  MemoryStartsFile at_late_request;
  Check(RunUntilThePlug(at_late_request, kLateRequestSeconds, kLateRequestSeconds) && RunUntilThePlug(at_late_request, kLateRequestSeconds, kLateRequestSeconds) &&
            !at_late_request.Boot(),
        kName, "so do two starts whose first request after the start's span took the kernel down");
  MemoryStartsFile at_early_request;
  Check(RunUntilThePlug(at_early_request, kEarlyRequestSeconds, kEarlyRequestSeconds) &&
            RunUntilThePlug(at_early_request, kProofSeconds + kEarlyRequestSeconds - kSecondShort, kEarlyRequestSeconds) && !at_early_request.Boot(),
        kName, "and two whose first request during the start's span did");
  MemoryStartsFile between;
  Check(RunUntilThePlug(between, kLateRequestSeconds, kLateRequestSeconds) && RunUntilThePlug(between, kProofSeconds) &&
            RunUntilThePlug(between, kLateRequestSeconds, kLateRequestSeconds) && between.Boot(),
        kName, "a proven start between two such starts breaks the row");
}

void TestAProofThatCannotBeWritten() {
  MemoryStartsFile file;
  file.Boot();
  StartProof proof(file, 0);
  file.refuses = true;
  Check(proof.Step(kProofSeconds) == SpanStep::kCountNotWritten, kName, "a proof the card refuses is reported");
  Check(proof.Step(kProofSeconds + kStepSeconds) == SpanStep::kNothing, kName, "and not tried again");
  Check(!proof.Arrives(), kName, "a first request's count the card refuses is reported");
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
  TestAStartNobodyAsksIsProven();
  TestALateFirstRequestOpensASpan();
  TestAnEarlyFirstRequestKeepsTheStartsCount();
  TestAnAdminThatFailsStillStaysOff();
  TestAProofThatCannotBeWritten();
  TestTheCountAfterAStart();
  TestTheLimitIsReachedByStartsWithoutProof();
  TestReadingAFile();
  TestADamagedFileKeepsTheAdminOff();
  TestTheFileText();
  TestTheResetWritesNoStarts();
  TestABootWithTheAdminOffClearsTheCountAfterItsTime();
  return prvsly::test::Finish();
}
