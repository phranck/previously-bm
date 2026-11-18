/**
 * @file keyboards.cpp
 * @brief The USB keyboards: see `keyboards.hpp`.
 *
 * Based on BMC64's kernel.cpp; those parts remain under the Apache License
 * 2.0 (sdcard/licenses/Apache-2.0.txt).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/input/keyboards.hpp"

#include "boards/raspberry-pi/circle/device_lookup.hpp"

#include "boards/raspberry-pi/input/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"

#include <circle/synchronize.h>

#include <algorithm>

namespace input {

namespace {

/// The name prefix of Circle's USB keyboards: `"ukbd"`, which Circle numbers
/// from `1`, each keyboard taking the lowest number free: `"ukbd1"`,
/// `"ukbd2"` and on.
/// `Keyboards::Attach()` looks for `"ukbd1"` to `"ukbd4"`.
constexpr const char *kKeyboardName = "ukbd";

}  // namespace

Keyboards::Keyboards() {
  for (unsigned index = 0; index < kMaxKeyboards; index++) {
    m_Slots.at(index) = {.owner = this, .index = index, .device = nullptr};
  }
}

void Keyboards::Attach(CDeviceNameService &names) {
  for (Slot &slot : m_Slots) {
    if (slot.device != nullptr) {
      continue;
    }
    slot.device = prvsly::FindDevice<CUSBKeyboardDevice>(names, kKeyboardName, slot.index + 1);
    if (slot.device == nullptr) {
      continue;
    }
    slot.device->RegisterRemovedHandler(RemovedHandler, &slot);
    slot.device->RegisterKeyStatusHandlerRaw(ReportHandler, FALSE, &slot);
    prvsly::LogLine(kLogSource, LogNotice) << "Keyboard " << slot.index + 1 << " connected";
  }
}

std::optional<KeyChange> Keyboards::Next() { return m_Queue.Pop(); }

bool Keyboards::Down(unsigned usage) const { return m_State.Held().Down(usage); }

std::uint8_t Keyboards::Modifiers() const { return m_State.Held().Modifiers(); }

void Keyboards::ReportHandler(unsigned char modifiers,
                              const unsigned char keys[kReportKeys],  // NOLINT(cppcoreguidelines-avoid-c-arrays): Circle's TKeyStatusHandlerRawEx
                              void *context) {
  const Slot &slot = *static_cast<Slot *>(context);
  KeyReport report{.modifiers = modifiers};
  std::copy_n(keys, kReportKeys, report.keys.begin());
  slot.owner->Take(slot.index, report);
}

void Keyboards::RemovedHandler(CDevice * /*device*/, void *context) {
  Slot &slot = *static_cast<Slot *>(context);
  // The USB interrupt merges reports into the same state and queue; masked,
  // it can't come in between.
  EnterCritical(IRQ_LEVEL);
  slot.owner->Take(slot.index, KeyReport{});
  LeaveCritical();
  slot.device = nullptr;
}

void Keyboards::Take(unsigned keyboard, const KeyReport &report) {
  m_State.Report(keyboard, report, [this](const KeyChange &change) {
    // A full queue means the emulator isn't reading: a press is dropped, a
    // release of a key passed on pressed always fits.
    static_cast<void>(m_Queue.Push(change));
  });
}

}  // namespace input
