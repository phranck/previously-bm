//
// usb_bolt_rollover_test.cpp
//
// Tests of Circle's USB keyboard drivers (lib/usb/usbkeyboard.cpp,
// lib/usb/usbkeyboardbolt.cpp and lib/usb/usbkeyboard8bitdo.cpp in the pinned
// integration). A keyboard that has more keys down than its report holds fills
// every key field with ErrorRollOver (0x01). The generic report handler keeps
// the keys it knew and updates only the modifiers on such a report, while the
// raw handler still gets it. The Bolt and the 8BitDo driver turn their key
// bitmaps into such boot reports, in usage order, and report a rollover above
// six keys.
//
// The real driver runs against stand-ins for the USB HID device below it and
// the keyboard behaviour above it (tests/circle/usb_stubs/), which records
// each key the driver reports.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/input/keyboardbehaviour.h>
#include <circle/usb/usbkeyboard.h>
#include <circle/usb/usbkeyboard8bitdo.h>
#include <circle/usb/usbkeyboardbolt.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <vector>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "USB keyboard rollover";
constexpr u8 kLeftShift = 0x02;      ///< The Left Shift bit of the modifier byte.
constexpr u8 kLeftShiftKey = 0x81;   ///< Left Shift as the behaviour gets it: `0x80` plus its bit.
constexpr u8 kRollOver = 0x01;       ///< ErrorRollOver.
constexpr u8 kKeyA = 0x04;           ///< The usage of A.
constexpr u8 kKeyB = 0x05;           ///< The usage of B.
constexpr u8 kKeyC = 0x06;           ///< The usage of C.
constexpr unsigned kBoltReportSize = 16;  ///< The size of a Bolt bitmap report.
constexpr unsigned kEightBitDoReportSize = 17;  ///< The size of an 8BitDo bitmap report: an ID, the modifiers and 15 bitmap bytes.
constexpr u8 kEightBitDoBitmapId = 0x0A;        ///< One of the two first bytes the 8BitDo driver takes as a bitmap report.

using BootReport = std::array<u8, USBKEYB_REPORT_SIZE>;  ///< A boot report: modifiers, reserved, six keys.
using BitmapReport = std::array<u8, kBoltReportSize>;    ///< A Bolt report: modifiers and a bitmap of 120 keys.
using RawKeys = std::array<u8, 6>;                       ///< The six key fields the raw handler gets.
using EightBitDoReport = std::array<u8, kEightBitDoReportSize>;  ///< An 8BitDo report: ID, modifiers and a bitmap by usage.

/// @brief What the raw handler got last.
struct RawReport {
  u8 modifiers = 0;  ///< The modifier byte; `0` by default.
  RawKeys keys{};    ///< The six key fields; all `0` by default.

  /// @brief Whether two raw reports are the same.
  bool operator==(const RawReport &other) const = default;
};

std::optional<RawReport> g_raw;  ///< The last raw report, or none since the last `TakeRaw()`.

/// @brief Records a raw report, as an application's raw handler gets it.
/// @param modifiers The modifier byte.
/// @param keys The six key fields.
/// @param arg Unused.
void RawHandler(unsigned char modifiers, const unsigned char keys[6], [[maybe_unused]] void *arg) {
  RawReport report{.modifiers = modifiers};
  for (unsigned index = 0; index < report.keys.size(); index++) {
    report.keys.at(index) = keys[index];
  }
  g_raw = report;
}

/// @brief Takes the last raw report.
/// @return It, or none if the raw handler got none since the last call.
std::optional<RawReport> TakeRaw() {
  std::optional<RawReport> raw = g_raw;
  g_raw.reset();
  return raw;
}

CUSBFunction g_function;  ///< The function the keyboards under test are found as.

/// @brief A boot keyboard, with its report handler open to the test, in mixed mode, so both handlers get each report.
class BootKeyboard : public CUSBKeyboardDevice {
 public:
  BootKeyboard() : CUSBKeyboardDevice(&g_function) { RegisterKeyStatusHandlerRaw(RawHandler, TRUE, nullptr); }
  using CUSBKeyboardDevice::ReportHandler;
};

/// @brief A Bolt keyboard, with its report handler open to the test, in mixed mode.
class BoltKeyboard : public CUSBKeyboardBoltDevice {
 public:
  BoltKeyboard() : CUSBKeyboardBoltDevice(&g_function) { RegisterKeyStatusHandlerRaw(RawHandler, TRUE, nullptr); }
  using CUSBKeyboardBoltDevice::ReportHandler;
};

/// @brief An 8BitDo keyboard, with its report handler open to the test, in mixed mode.
class EightBitDoKeyboard : public CUSBKeyboard8BitDoDevice {
 public:
  EightBitDoKeyboard() : CUSBKeyboard8BitDoDevice(&g_function) { RegisterKeyStatusHandlerRaw(RawHandler, TRUE, nullptr); }
  using CUSBKeyboard8BitDoDevice::ReportHandler;
};

/// @brief A boot report.
/// @param modifiers The modifier byte.
/// @param keys The key fields, up to six.
/// @return The report.
BootReport Boot(u8 modifiers, std::initializer_list<u8> keys) {
  BootReport report{};
  report.at(0) = modifiers;
  unsigned field = 2;
  for (const u8 key : keys) {
    report.at(field++) = key;
  }
  return report;
}

/// @brief A boot report of a rollover.
/// @param modifiers The modifier byte.
/// @return The report, with ErrorRollOver in all six key fields.
BootReport RollOver(u8 modifiers) {
  return Boot(modifiers, {kRollOver, kRollOver, kRollOver, kRollOver, kRollOver, kRollOver});
}

/// @brief A Bolt report.
/// @param modifiers The modifier byte.
/// @param bits The bits of the keys that are down.
/// @return The report.
BitmapReport Bitmap(u8 modifiers, std::initializer_list<unsigned> bits) {
  BitmapReport report{};
  report.at(0) = modifiers;
  for (const unsigned bit : bits) {
    report.at(1 + (bit / 8)) |= static_cast<u8>(1U << (bit % 8));
  }
  return report;
}

/// @brief An 8BitDo bitmap report.
/// @param modifiers The modifier byte.
/// @param usages The usages of the keys that are down, from `0x04` to `0x77`.
/// @return The report.
EightBitDoReport EightBitDoBitmap(u8 modifiers, std::initializer_list<u8> usages) {
  EightBitDoReport report{};
  report.at(0) = kEightBitDoBitmapId;
  report.at(1) = modifiers;
  for (const u8 usage : usages) {
    report.at(2 + (usage / 8)) |= static_cast<u8>(1U << (usage % 8));
  }
  return report;
}

/// @brief Hands an 8BitDo bitmap report to an 8BitDo keyboard.
/// @param keyboard The keyboard.
/// @param report The report.
/// @return The boot report the raw handler got, or none.
std::optional<RawReport> Decode(EightBitDoKeyboard &keyboard, const EightBitDoReport &report) {
  keyboard.ReportHandler(report.data(), static_cast<unsigned>(report.size()));
  CKeyboardBehaviour::TakeEvents();
  return TakeRaw();
}

/// @brief Hands a boot report to a keyboard.
/// @param keyboard The keyboard.
/// @param report The report.
/// @return The keys the keyboard reported going down or up.
std::vector<TKeyEvent> Send(BootKeyboard &keyboard, const BootReport &report) {
  keyboard.ReportHandler(report.data(), static_cast<unsigned>(report.size()));
  return CKeyboardBehaviour::TakeEvents();
}

/// @brief Hands a Bolt report to a Bolt keyboard.
/// @param keyboard The keyboard.
/// @param report The report.
/// @return The boot report the raw handler got, or none.
std::optional<RawReport> Decode(BoltKeyboard &keyboard, const BitmapReport &report) {
  keyboard.ReportHandler(report.data(), static_cast<unsigned>(report.size()));
  CKeyboardBehaviour::TakeEvents();
  return TakeRaw();
}

/// @brief The raw report of a boot report.
/// @param report The boot report.
/// @return Its modifiers and six key fields.
RawReport Raw(const BootReport &report) {
  RawReport raw{.modifiers = report.at(0)};
  for (unsigned index = 0; index < raw.keys.size(); index++) {
    raw.keys.at(index) = report.at(2 + index);
  }
  return raw;
}

void TestRollOverKeepsTheKeys() {
  BootKeyboard keyboard;
  Check(Send(keyboard, Boot(0, {kKeyA, kKeyB})) == std::vector<TKeyEvent>{{true, kKeyA}, {true, kKeyB}}, kName,
        "A and B go down");
  Check(Send(keyboard, RollOver(0)).empty(), kName, "a rollover reports no key, neither ErrorRollOver nor a release");
  Check(Send(keyboard, Boot(0, {kKeyA, kKeyB, kKeyC})) == std::vector<TKeyEvent>{{true, kKeyC}}, kName,
        "after the rollover A and B are still down, and only C goes down");
  Check(Send(keyboard, Boot(0, {})) == std::vector<TKeyEvent>{{false, kKeyA}, {false, kKeyB}, {false, kKeyC}}, kName,
        "and all three go up together");
}

void TestRollOverUpdatesTheModifiers() {
  BootKeyboard keyboard;
  Check(Send(keyboard, RollOver(kLeftShift)) == std::vector<TKeyEvent>{{true, kLeftShiftKey}}, kName,
        "Left Shift goes down in a rollover");
  Check(Send(keyboard, RollOver(0)) == std::vector<TKeyEvent>{{false, kLeftShiftKey}}, kName,
        "and goes up in the next one");
  Check(Send(keyboard, Boot(0, {})).empty(), kName, "and stays up after it");
}

void TestTheRawHandlerGetsTheRollOver() {
  BootKeyboard keyboard;
  TakeRaw();
  Send(keyboard, RollOver(kLeftShift));
  Check(TakeRaw() == Raw(RollOver(kLeftShift)), kName, "the raw handler gets the rollover as it is");
}

void TestBoltKeyRangesAndModifiers() {
  BoltKeyboard keyboard;
  Check(Decode(keyboard, Bitmap(kLeftShift, {0})) == Raw(Boot(kLeftShift, {kKeyA})), kName,
        "a Bolt A and Left Shift keep their usages");
  Check(Decode(keyboard, Bitmap(0, {111})) == Raw(Boot(0, {0x73})), kName, "the first range ends at F24");
  Check(Decode(keyboard, Bitmap(0, {112})) == Raw(Boot(0, {0x87})) &&
            Decode(keyboard, Bitmap(0, {116})) == Raw(Boot(0, {0x8B})),
        kName, "the international-key range is kept");
  Check(Decode(keyboard, Bitmap(0, {117})) == Raw(Boot(0, {0x90})) &&
            Decode(keyboard, Bitmap(0, {119})) == Raw(Boot(0, {0x92})),
        kName, "the LANG range is kept");
}

void TestBoltSixKeysAreOrdered() {
  BoltKeyboard keyboard;
  Check(Decode(keyboard, Bitmap(0, {117, 0, 40, 3, 112, 22})) == Raw(Boot(0, {0x04, 0x07, 0x1A, 0x2C, 0x87, 0x90})),
        kName, "six Bolt keys are reported in usage order");
}

void TestBoltSevenKeysAreRollOver() {
  BoltKeyboard keyboard;
  Check(Decode(keyboard, Bitmap(kLeftShift, {0, 1, 2, 3, 4, 5, 6})) == Raw(RollOver(kLeftShift)), kName,
        "seven Bolt keys are a rollover, with the modifiers kept");
  Check(Decode(keyboard, Bitmap(0, {0, 1, 2, 3, 4, 5, 119})) == Raw(RollOver(0)), kName,
        "a seventh key in the LANG range is a rollover too");
}

void TestBoltRollOverKeepsTheKeys() {
  BoltKeyboard keyboard;
  keyboard.ReportHandler(Bitmap(0, {0, 1}).data(), kBoltReportSize);
  Check(CKeyboardBehaviour::TakeEvents() == std::vector<TKeyEvent>{{true, kKeyA}, {true, kKeyB}}, kName,
        "a Bolt A and B go down");
  keyboard.ReportHandler(Bitmap(0, {0, 1, 2, 3, 4, 5, 6}).data(), kBoltReportSize);
  Check(CKeyboardBehaviour::TakeEvents().empty(), kName, "seven Bolt keys report nothing, so A and B stay down");
}

void TestBoltOtherSizeIsRefused() {
  BoltKeyboard keyboard;
  TakeRaw();
  const std::array<u8, 12> report{};
  keyboard.ReportHandler(report.data(), static_cast<unsigned>(report.size()));
  Check(!TakeRaw().has_value() && CKeyboardBehaviour::TakeEvents().empty(), kName,
        "a Bolt report of another size reaches no handler");
}

void TestEightBitDoSixKeysAreOrdered() {
  EightBitDoKeyboard keyboard;
  Check(Decode(keyboard, EightBitDoBitmap(kLeftShift, {0x77, 0x04, 0x2C, 0x07, 0x1A, 0x50})) ==
            Raw(Boot(kLeftShift, {0x04, 0x07, 0x1A, 0x2C, 0x50, 0x77})),
        kName, "six 8BitDo keys are reported in usage order, with the modifiers kept");
}

void TestEightBitDoSevenKeysAreRollOver() {
  EightBitDoKeyboard keyboard;
  Check(Decode(keyboard, EightBitDoBitmap(kLeftShift, {0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x77})) ==
            Raw(RollOver(kLeftShift)),
        kName, "seven 8BitDo keys are a rollover, with the modifiers kept");
}

void TestEightBitDoRollOverKeepsTheKeys() {
  EightBitDoKeyboard keyboard;
  keyboard.ReportHandler(EightBitDoBitmap(0, {0x10, 0x11, 0x12, 0x13, 0x14, 0x15}).data(), kEightBitDoReportSize);
  CKeyboardBehaviour::TakeEvents();
  keyboard.ReportHandler(EightBitDoBitmap(0, {0x04, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15}).data(),
                         kEightBitDoReportSize);
  Check(CKeyboardBehaviour::TakeEvents().empty(), kName,
        "a seventh 8BitDo key below six held keys releases none of them and reports nothing");
}

}  // namespace

/// @brief Reports a failed `assert()` of Circle's code and stops the program, as Circle's `assert.h` expects.
/// @param pExpr The expression that failed.
/// @param pFile The file it stands in.
/// @param nLine The line it stands on.
extern "C" void assertion_failed(const char *pExpr, const char *pFile, unsigned nLine) {
  static_cast<void>(std::fprintf(stderr, "assertion failed: %s (%s:%u)\n", pExpr, pFile, nLine));
  std::abort();
}

int main() {
  TestRollOverKeepsTheKeys();
  TestRollOverUpdatesTheModifiers();
  TestTheRawHandlerGetsTheRollOver();
  TestBoltKeyRangesAndModifiers();
  TestBoltSixKeysAreOrdered();
  TestBoltSevenKeysAreRollOver();
  TestBoltRollOverKeepsTheKeys();
  TestBoltOtherSizeIsRefused();
  TestEightBitDoSixKeysAreOrdered();
  TestEightBitDoSevenKeysAreRollOver();
  TestEightBitDoRollOverKeepsTheKeys();
  return prvsly::test::Finish();
}
