/**
 * @file pi_emulator.cpp
 * @brief The emulator under the Pi's admin: see `pi_emulator.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-emulator/pi_emulator.hpp"

#include "boards/raspberry-pi/circle/task_sleep.hpp"
#include "core/input/usages.h"
#include "core/screenshot/screen_capture.hpp"
#include "emulator/previous/input/next_input.h"
#include "emulator/previous/machine/next_machine.h"
#include "host/clock.h"

#include <cmath>

namespace prvsly {

namespace {

/// Milliseconds in a second: `1000`, for a wait given in seconds.
constexpr double kMillisecondsPerSecond = 1000.0;

}  // namespace

bool PiEmulator::Running() const { return prvsly_next_runs() != 0; }

bool PiEmulator::Ready() const { return prvsly_next_previous_runs() != 0; }

std::uint32_t PiEmulator::Starts() const { return prvsly_next_starts(); }

std::optional<std::uint32_t> PiEmulator::UptimeSeconds() const {
  if (!Running()) {
    return std::nullopt;
  }
  const double age = prvsly_time() - prvsly_next_switched_on_at();
  return age > 0.0 ? static_cast<std::uint32_t>(std::floor(age)) : 0;
}

bool PiEmulator::PressPower() {
  if (!Running()) {
    return false;
  }
  prvsly_next_press_power_key();
  return true;
}

bool PiEmulator::PressConfirm() {
  if (!Running()) {
    return false;
  }
  prvsly_next_tap_key(PRVSLY_USAGE_RETURN);
  return true;
}

bool PiEmulator::SwitchOff() {
  if (!Ready()) {
    return false;
  }
  prvsly_next_request_switch_off();
  return true;
}

bool PiEmulator::SwitchOn() {
  if (!Ready()) {
    return false;
  }
  prvsly_next_request_restart();
  return true;
}

std::optional<png::RgbImage> PiEmulator::Screen() {
  const Capture capture = TheScreenCapture().Take(SleepAsATask);
  if (capture.result != CaptureResult::kTaken) {
    return std::nullopt;
  }
  return png::RgbImage{.width = capture.width, .height = capture.height, .rgb = capture.Pixels()};
}

void PiEmulator::Wait(double seconds) { SleepAsATask(static_cast<unsigned>(seconds * kMillisecondsPerSecond)); }

}  // namespace prvsly
