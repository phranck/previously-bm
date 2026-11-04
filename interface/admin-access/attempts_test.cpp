/**
 * @file attempts_test.cpp
 * @brief Tests how often a source may get the password wrong (`attempts.hpp`).
 *
 * The cases of the Python service's `test_password.py` for attempts, with a
 * clock the test sets, plus the table that holds thirty-two sources and no more.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/attempts.hpp"

namespace {

using prvsly::admin::Attempts;
using prvsly::admin::kSourcesMax;
using prvsly::admin::kWrongAttempts;
using prvsly::admin::SourceAddress;
using prvsly::test::Check;

constexpr const char *kName = "attempts";

/// The address 10.0.0.23.
constexpr SourceAddress kSource = 0x0A000017;

/// The address 10.0.0.24.
constexpr SourceAddress kOther = 0x0A000018;

void TestRefusedAfterTooMany() {
  Attempts attempts(3, 300.0);
  bool refused_early = false;
  for (int guess = 0; guess < 3; ++guess) {
    refused_early = refused_early || attempts.TooMany(kSource, 0.0);
    attempts.Wrong(kSource, 0.0);
  }
  Check(!refused_early && attempts.TooMany(kSource, 0.0), kName, "a source is refused after as many wrong answers as are allowed");
}

void TestDefault() {
  Attempts attempts;
  for (unsigned guess = 0; guess + 1 < kWrongAttempts; ++guess) {
    attempts.Wrong(kSource, 1.0);
  }
  Check(!attempts.TooMany(kSource, 1.0), kName, "one wrong answer fewer than ten is still allowed");
  attempts.Wrong(kSource, 1.0);
  Check(attempts.TooMany(kSource, 1.0), kName, "the default allowed number of wrong answers is the last one allowed");
}

void TestPerSource() {
  Attempts attempts(1, 300.0);
  attempts.Wrong(kSource, 0.0);
  Check(attempts.TooMany(kSource, 0.0) && !attempts.TooMany(kOther, 0.0), kName, "one source guessing does not refuse another");
}

void TestRightAnswerForgets() {
  Attempts attempts(2, 300.0);
  attempts.Wrong(kSource, 0.0);
  attempts.Forget(kSource);
  attempts.Wrong(kSource, 0.0);
  Check(!attempts.TooMany(kSource, 0.0), kName, "a right answer forgets what came before it");
  attempts.Forget(kOther);
  Check(!attempts.TooMany(kOther, 0.0), kName, "forgetting a source never seen is nothing");
}

void TestWindow() {
  Attempts attempts(2, 300.0);
  attempts.Wrong(kSource, 0.0);
  attempts.Wrong(kSource, 299.0);
  Check(attempts.TooMany(kSource, 299.0), kName, "wrong answers count inside the window");
  Check(!attempts.TooMany(kSource, 300.0), kName, "and are forgotten once it has passed, or one bad evening would lock a machine out for good");
  attempts.Wrong(kSource, 301.0);
  Check(!attempts.TooMany(kSource, 301.0), kName, "a wrong answer after the window starts a count of its own");
  Attempts none(1, -1.0);
  none.Wrong(kSource, 0.0);
  Check(!none.TooMany(kSource, 0.0), kName, "a window of less than no time forgets at once");
}

void TestTableFull() {
  Attempts attempts(1, 300.0);
  for (SourceAddress source = 0; source < kSourcesMax; ++source) {
    attempts.Wrong(source, static_cast<double>(source));
  }
  Check(attempts.TooMany(0, 40.0) && attempts.TooMany(kSourcesMax - 1, 40.0), kName, "thirty-two sources are counted");
  attempts.Wrong(kSourcesMax, 40.0);
  Check(attempts.TooMany(kSourcesMax, 40.0), kName, "a thirty-third is counted");
  Check(!attempts.TooMany(0, 40.0), kName, "the source whose window started first makes room");
  bool others_counted = true;
  for (SourceAddress source = 1; source < kSourcesMax; ++source) {
    others_counted = others_counted && attempts.TooMany(source, 40.0);
  }
  Check(others_counted, kName, "and the thirty-one others still are");
}

}  // namespace

int main() {
  TestRefusedAfterTooMany();
  TestDefault();
  TestPerSource();
  TestRightAnswerForgets();
  TestWindow();
  TestTableFull();
  return prvsly::test::Finish();
}
