/**
 * @file pi_emulator.cpp
 * @brief The emulator under the Pi's admin: see `pi_emulator.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-emulator/pi_emulator.hpp"

#include "boards/raspberry-pi/circle/task_sleep.hpp"
#include "core/screenshot/screen_capture.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/state.hpp"
#include "host/clock.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace prvsly {

namespace {

/// Milliseconds in a second: `1000`, for a wait given in seconds.
constexpr double kMillisecondsPerSecond = 1000.0;

/**
 * @brief The NeXT's running seconds.
 * @param progress Where its run is.
 * @return The whole seconds since `RunProgress::switched_on_at`, rounded
 *         down, and `0` where the clock has not reached it; none while the
 *         NeXT does not run.
 */
std::optional<std::uint32_t> UptimeOf(const machine::RunProgress &progress) {
  if (!progress.running) {
    return std::nullopt;
  }
  const double age = prvsly_time() - progress.switched_on_at;
  return age > 0.0 ? static_cast<std::uint32_t>(std::floor(age)) : 0;
}

/**
 * @brief What the Pi is about to do, as the emulator announces it.
 * @return `admin::PowerUnderWay::kRestart` or `kOff` while
 *         `prvsly_next_power_under_way()` says so; `kNone` otherwise.
 */
admin::PowerUnderWay PowerUnderWay() {
  switch (prvsly_next_power_under_way()) {
  case PRVSLY_POWER_RESTART:
    return admin::PowerUnderWay::kRestart;
  case PRVSLY_POWER_OFF:
    return admin::PowerUnderWay::kOff;
  default:
    return admin::PowerUnderWay::kNone;
  }
}

}  // namespace

admin::EmulatorRun PiEmulator::Run() const {
  const machine::NextRun run = machine::LatestRun();
  return {.running = run.progress.running,
          .ready = run.progress.ready,
          .starts = run.progress.starts,
          .uptime = UptimeOf(run.progress),
          .dialog = run.dialog,
          .screen = run.screen,
          .power = PowerUnderWay()};
}

bool PiEmulator::PressPower() {
  if (!Running()) {
    return false;
  }
  prvsly_next_request_power_key();
  return true;
}

bool PiEmulator::PressConfirm() {
  if (!Running()) {
    return false;
  }
  prvsly_next_request_panel_answer();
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

bool PiEmulator::StartWithFileSettings() {
  prvsly_next_request_file_settings();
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
