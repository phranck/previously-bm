/**
 * @file mouse.cpp
 * @brief The USB mouse: see `mouse.hpp`.
 *
 * Based on BMC64's kernel.cpp; those parts remain under the Apache License
 * 2.0 (sdcard/licenses/Apache-2.0.txt).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/input/mouse.hpp"

#include "boards/raspberry-pi/circle/device_lookup.hpp"

#include "boards/raspberry-pi/input/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"

namespace input {

namespace {

/// The name prefix of Circle's mouse, which stands for all USB mice:
/// `"mouse"`. `Mouse::Attach()` looks it up with `kMouseNumber`.
constexpr const char *kMouseName = "mouse";
/// Its number: `1`, as Circle names it `"mouse1"`. Circle presents every USB
/// mouse as this one device, so no other number is looked for.
constexpr unsigned kMouseNumber = 1;

}  // namespace

void Mouse::Attach(CDeviceNameService &names) {
  if (m_pDevice != nullptr) {
    return;
  }
  m_pDevice = prvsly::FindDevice<CMouseDevice>(names, kMouseName, kMouseNumber);
  if (m_pDevice == nullptr) {
    return;
  }
  m_pDevice->RegisterRemovedHandler(RemovedHandler, this);
  m_pDevice->RegisterStatusHandler(StatusHandler, this);
  m_bConnected.store(true, std::memory_order_release);
  prvsly::LogLine(kLogSource, LogNotice) << "Mouse connected";
}

MouseMotion Mouse::Take() {
  return {.dx = m_nDx.exchange(0, std::memory_order_relaxed),
          .dy = m_nDy.exchange(0, std::memory_order_relaxed),
          .buttons = m_nButtons.load(std::memory_order_acquire)};
}

bool Mouse::Connected() const { return m_bConnected.load(std::memory_order_acquire); }

void Mouse::StatusHandler(unsigned buttons, int dx, int dy, int /*wheel*/, void *context) {  // NOLINT(bugprone-easily-swappable-parameters): Circle's TMouseStatusHandlerEx
  Mouse &mouse = *static_cast<Mouse *>(context);
  mouse.m_nDx.fetch_add(dx, std::memory_order_relaxed);
  mouse.m_nDy.fetch_add(dy, std::memory_order_relaxed);
  mouse.m_nButtons.store(buttons & kMouseButtons, std::memory_order_release);
}

void Mouse::RemovedHandler(CDevice * /*device*/, void *context) {
  Mouse &mouse = *static_cast<Mouse *>(context);
  mouse.m_bConnected.store(false, std::memory_order_release);
  mouse.m_nButtons.store(0, std::memory_order_release);
  mouse.m_pDevice = nullptr;
}

}  // namespace input
