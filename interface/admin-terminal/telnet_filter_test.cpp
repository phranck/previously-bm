/**
 * @file telnet_filter_test.cpp
 * @brief Tests the Telnet filter (`telnet_filter.hpp`): what it takes out of the NeXT's bytes, what it answers, and how it escapes keystrokes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-terminal/telnet_filter.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::kTelnetRepliesBytesMax;
using prvsly::admin::kTerminalSizeMax;
using prvsly::admin::TelnetFilter;
using prvsly::admin::TerminalSize;
using prvsly::test::Check;

constexpr const char *kName = "telnet_filter";
constexpr TerminalSize kStartSize{.rows = 24, .columns = 80};                // the size the tests' terminal starts with
constexpr TerminalSize kTallSize{.rows = kTerminalSizeMax, .columns = 100};  // a new size whose rows are Telnet's IAC byte
constexpr std::size_t kFlood = 200;    // more requests for unknown options than the answers have room for

// Telnet's bytes, as the NeXT sends them (RFC 854, 1091, 1073).
const std::string kIac = "\xff";
const std::string kDont = "\xfe";
const std::string kDo = "\xfd";
const std::string kWont = "\xfc";
const std::string kWill = "\xfb";
const std::string kSb = "\xfa";
const std::string kSe = "\xf0";
const std::string kEcho = "\x01";
const std::string kGoAhead = "\x03";
const std::string kType = "\x18";
const std::string kSize = "\x1f";
const std::string kUnknown = "\x63";
const std::string kNul(1, '\0');

/**
 * @brief A filter started over for the tests' terminal.
 * @return It.
 */
TelnetFilter Fresh() {
  TelnetFilter filter;
  filter.Reset(kStartSize);
  return filter;
}

/**
 * @brief Hands bytes to a filter and keeps the text.
 * @param filter The filter.
 * @param bytes The bytes.
 * @return The text.
 */
std::string Read(TelnetFilter &filter, std::string_view bytes) {
  std::string out(bytes.size(), '\0');
  out.resize(filter.FromNext(bytes, out));
  return out;
}

/**
 * @brief Takes the filter's answers.
 * @param filter The filter.
 * @return Them, and none wait afterwards.
 */
std::string Replies(TelnetFilter &filter) {
  const std::span<const char> replies = filter.Replies();
  std::string taken(replies.data(), replies.size());
  filter.ClearReplies();
  return taken;
}

void TestTextPassesThrough() {
  TelnetFilter filter = Fresh();
  Check(Read(filter, "login: ") == "login: " && Replies(filter).empty(), kName, "text without commands passes as it is");
  Check(Read(filter, "a" + kIac + kIac + "b") == "a\xff" "b", kName, "a doubled 0xFF is one data byte");
  Check(Read(filter, "x\r" + kNul + "y\r\n") == "x\ry\r\n", kName, "the NUL after a carriage return goes, a line feed stays");
  Check(Read(filter, "z\r") == "z\r" && Read(filter, kNul + "w") == "w", kName, "also where the NUL comes in the next read");
}

void TestCommandsAreTakenOut() {
  TelnetFilter filter = Fresh();
  Check(Read(filter, "a" + kIac + kWill + kEcho + "b" + kIac + "\xf1" + "c") == "abc", kName, "an option and a NOP are taken out of the text");
  Check(Replies(filter) == kIac + kDo + kEcho, kName, "and the NeXT's echo is agreed to");
  Check(Read(filter, kIac) == "" && Read(filter, kWill) == "" && Read(filter, kGoAhead + "d") == "d", kName, "a command split over three reads is taken out whole");
  Check(Replies(filter) == kIac + kDo + kGoAhead, kName, "and suppressing go-ahead is agreed to");
}

void TestNoAnswerLoops() {
  TelnetFilter filter = Fresh();
  static_cast<void>(Read(filter, kIac + kWill + kEcho));
  static_cast<void>(Replies(filter));
  static_cast<void>(Read(filter, kIac + kWill + kEcho));
  Check(Replies(filter).empty(), kName, "an option asked for again while it is on is not answered again (RFC 1143)");
  static_cast<void>(Read(filter, kIac + kWont + kEcho));
  Check(Replies(filter) == kIac + kDont + kEcho, kName, "its end is agreed to once");
  static_cast<void>(Read(filter, kIac + kWont + kEcho));
  Check(Replies(filter).empty(), kName, "and not again");
}

void TestUnknownOptionsAreRefused() {
  TelnetFilter filter = Fresh();
  static_cast<void>(Read(filter, kIac + kWill + kUnknown + kIac + kDo + kUnknown + kIac + kWont + kUnknown + kIac + kDont + kUnknown));
  Check(Replies(filter) == kIac + kDont + kUnknown + kIac + kWont + kUnknown, kName, "an unknown option offered or asked for is refused, its end needs no answer");
  static_cast<void>(Read(filter, kIac + kDo + kEcho + kIac + kWill + kSize));
  Check(Replies(filter) == kIac + kWont + kEcho + kIac + kDont + kSize, kName, "so is the echo asked of the terminal, and the size offered by the NeXT");
}

void TestTheType() {
  TelnetFilter filter = Fresh();
  static_cast<void>(Read(filter, kIac + kSb + kType + "\x01" + kIac + kSe));
  Check(Replies(filter).empty(), kName, "a request for the type before it was agreed is not answered");
  static_cast<void>(Read(filter, kIac + kDo + kType));
  Check(Replies(filter) == kIac + kWill + kType, kName, "the terminal's type is offered when asked");
  Check(Read(filter, "a" + kIac + kSb + kType + "\x01" + kIac + kSe + "b") == "ab", kName, "the request for it is taken out of the text");
  Check(Replies(filter) == kIac + kSb + kType + kNul + "vt100" + kIac + kSe, kName, "and answered with vt100");
}

void TestTheSize() {
  TelnetFilter filter = Fresh();
  filter.Resize(kStartSize);
  Check(Replies(filter).empty(), kName, "a size before the NeXT asked for it is not sent");
  static_cast<void>(Read(filter, kIac + kDo + kSize));
  Check(Replies(filter) == kIac + kWill + kSize + kIac + kSb + kSize + kNul + "\x50" + kNul + "\x18" + kIac + kSe, kName,
        "asked for the size, the filter agrees and sends columns and rows");
  filter.Resize(kTallSize);
  Check(Replies(filter) == kIac + kSb + kSize + kNul + "\x64" + kNul + kIac + kIac + kIac + kSe, kName, "a new size is sent, a 255 doubled");
}

void TestALongSubnegotiationIsSkipped() {
  TelnetFilter filter = Fresh();
  static_cast<void>(Read(filter, kIac + kDo + kType));
  static_cast<void>(Replies(filter));
  Check(Read(filter, kIac + kSb + kType + "\x01" + std::string(40, 'q') + kIac + kSe + "after") == "after", kName, "a subnegotiation longer than the filter reads is skipped to its end");
  Check(Replies(filter).empty(), kName, "and answered with nothing");
}

void TestTheAnswersAreBounded() {
  TelnetFilter filter = Fresh();
  std::string flood;
  for (std::size_t asked = 0; asked < kFlood; ++asked) {
    flood += kIac + kDo + kUnknown;
  }
  static_cast<void>(Read(filter, flood));
  Check(filter.Replies().size() <= kTelnetRepliesBytesMax && !filter.Replies().empty(), kName, "a NeXT that asks without end fills the answers only up to their room");
}

void TestKeystrokesAreEscaped() {
  const std::string keys = "a\xff\rb";
  std::string out(2 * keys.size(), '\0');
  out.resize(TelnetFilter::EscapeKeys(keys, out));
  Check(out == "a" + kIac + kIac + "\r" + kNul + "b", kName, "a keystroke's 0xFF is doubled and a carriage return gets its NUL");
}

void TestAResetForgetsTheOptions() {
  TelnetFilter filter = Fresh();
  static_cast<void>(Read(filter, kIac + kWill + kEcho + kIac));
  filter.Reset(kStartSize);
  Check(filter.Replies().empty() && Read(filter, kWill + "x") == kWill + "x", kName, "a reset drops the answers and a command half read");
  static_cast<void>(Read(filter, kIac + kWill + kEcho));
  Check(Replies(filter) == kIac + kDo + kEcho, kName, "and an option is answered again");
}

}  // namespace

int main() {
  TestTextPassesThrough();
  TestCommandsAreTakenOut();
  TestNoAnswerLoops();
  TestUnknownOptionsAreRefused();
  TestTheType();
  TestTheSize();
  TestALongSubnegotiationIsSkipped();
  TestTheAnswersAreBounded();
  TestKeystrokesAreEscaped();
  TestAResetForgetsTheOptions();
  return prvsly::test::Finish();
}
