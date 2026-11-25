//
// json_text_test.cpp
//
// Tests the JSON text whose room doubles until it fits
// (interface/admin-json/json_text.hpp): a value that fits at once, one that
// needs more room, one that fits no room, a room of nothing, and a writer that
// was misused.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-json/json_text.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <string>

namespace {

using prvsly::json::TextRoom;
using prvsly::json::WriteGrowingText;
using prvsly::json::Writer;
using prvsly::test::Check;

/// The name the checks of this test report under.
constexpr const char *kName = "json text";

/// The room the first attempt of these tests gets, in bytes: `4`, less than the value written.
constexpr std::size_t kStartBytes = 4;
/// The most room these tests allow, in bytes: `64`, enough for the value written.
constexpr std::size_t kMostBytes = 64;
/// The text written: `"abcdefghijkl"` with its quotes, fourteen bytes, so it needs the third room tried.
constexpr const char *kValue = "abcdefghijkl";
/// The spaces each level is indented by in the indented case: `2`.
constexpr std::size_t kIndent = 2;

/**
 * @brief Writes `kValue` into a growing text, counting the attempts.
 *
 * `TestGrows()` and `TestFitsNone()` both call it, so one instantiation of
 * `WriteGrowingText()` takes the room that fits and the end where none does;
 * the coverage gate counts the lines of a template's best instantiation.
 *
 * @param text The text written into.
 * @param room The rooms to try.
 * @param attempts Raised by one for each room tried.
 * @return What `WriteGrowingText()` returns.
 */
bool WriteLetters(std::string &text, const prvsly::json::TextRoom &room, std::size_t &attempts) {
  return WriteGrowingText(text, room, [&attempts](Writer &writer) {
    ++attempts;
    writer.String(kValue);
  });
}

void TestGrows() {
  std::string text;
  std::size_t attempts = 0;
  const bool written = WriteLetters(text, {.start = kStartBytes, .most = kMostBytes}, attempts);
  // 4 and 8 bytes are too small; 16 is the first room the fourteen bytes fit.
  constexpr std::size_t kAttemptsToFit = 3;
  Check(written && text == "\"abcdefghijkl\"" && attempts == kAttemptsToFit, kName, "a value that does not fit is written again into twice the room, and the text holds it alone");
}

void TestFitsAtOnce() {
  std::string text = "old";
  std::size_t attempts = 0;
  const bool written = WriteGrowingText(text, {.start = kMostBytes, .most = kMostBytes, .indent = kIndent}, [&attempts](Writer &writer) {
    ++attempts;
    writer.BeginArray();
    writer.Integer(1);
    writer.EndArray();
  });
  Check(written && text == "[\n  1\n]" && attempts == 1, kName, "a value that fits the first room is written once, with the indent asked");
}

void TestFitsNone() {
  std::string text = "old";
  std::size_t attempts = 0;
  // 4 and 8 bytes are tried, and the most allowed is 8.
  constexpr std::size_t kRoomsTried = 2;
  const bool written = WriteLetters(text, {.start = kStartBytes, .most = kStartBytes * kRoomsTried}, attempts);
  Check(!written && text.empty() && attempts == kRoomsTried, kName, "a value that fits no room up to the most is not written, and the text is left empty");
}

void TestNoRoom() {
  std::string text = "old";
  std::size_t attempts = 0;
  const bool written = WriteGrowingText(text, {}, [&attempts](Writer &writer) {
    ++attempts;
    writer.Null();
  });
  Check(!written && text.empty() && attempts == 0, kName, "a room of nothing writes nothing");
}

void TestMisused() {
  std::string text;
  const bool written = WriteGrowingText(text, {.start = kStartBytes, .most = kMostBytes}, [](Writer &writer) { writer.EndObject(); });
  Check(!written && text.empty(), kName, "a writer that was misused fails every room, so nothing is written");
}

}  // namespace

int main() {
  TestGrows();
  TestFitsAtOnce();
  TestFitsNone();
  TestNoRoom();
  TestMisused();
  return prvsly::test::Finish();
}
