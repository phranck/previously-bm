/**
 * @file previously_sim.cpp
 * @brief The desktop simulator's program: its options from the environment,
 *        then the NeXT.
 *
 * Run in the folder that stands in for the card, with a script on its
 * standard input (`script_line.hpp` lists the commands). The environment
 * gives the options, which `SimulatorOptions` in `simulator.hpp` describes
 * field by field:
 *
 * @verbatim
 *   PRVSLY_CMDLINE            settings as cmdline.txt has them ("root=." is the card)
 *   PRVSLY_SIM_REFRESH        the display's refresh rate, in Hz (60)
 *   PRVSLY_SIM_REFRESH_LATER  the display's refresh rate from the 30th frame on
 *   PRVSLY_SIM_RATE           the sound output's rate (44100; 48000 is a Pi 4 or 5's HDMI)
 *   PRVSLY_SIM_CHUNK          the frames the output takes at a time (1536 is the Pi 5's HDMI)
 *   PRVSLY_SIM_IP             the network's address from the 100th frame on
 *   PRVSLY_SIM_WIFI           Wi-Fi seems to run, with a few networks around
 *   PRVSLY_SIM_LIVE           the live page's port: real time and no script
 * @endverbatim
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/simulator/simulator.hpp"
#include "core/settings/settings_table.hpp"
#include "emulator/previous/machine/next_machine.h"

#include <cstdlib>
#include <exception>

namespace {

using prvsly::desktop::SimulatorOptions;

/// The lowest sound rate `PRVSLY_SIM_RATE` sets: `8000` Hz. Below it, and
/// for a value that isn't a whole number, the output keeps
/// `SoundPace::kLatencyRate`, `44100`.
constexpr int kLowestSoundRate = 8000;

/**
 * @brief An environment variable.
 * @param name Its name, one of the `PRVSLY_*` options above.
 * @return Its value, any text, or `nullptr` without it.
 */
const char *Environment(const char *name) { return std::getenv(name); }

/**
 * @brief A refresh rate from the environment.
 * @param name The variable, `PRVSLY_SIM_REFRESH` or `PRVSLY_SIM_REFRESH_LATER`.
 * @param fallback What it is without the variable, or where its value isn't
 *        a finite number above `0`: `SimClock` divides by it.
 * @return The rate in Hz, above `0`, or @p fallback.
 */
double RefreshRate(const char *name, double fallback) {
  const double rate = prvsly::ParseSettingReal(Environment(name), fallback);
  return rate > 0.0 ? rate : fallback;
}

/**
 * @brief The options, from the environment.
 *
 * A number that isn't one keeps the option's default, and so does a refresh
 * rate of `0` or below.
 *
 * @return Them, each as `SimulatorOptions` says.
 */
SimulatorOptions OptionsFromEnvironment() {
  SimulatorOptions options;
  if (const char *command_line = Environment("PRVSLY_CMDLINE")) {
    options.command_line = command_line;
  }
  options.refresh_rate = RefreshRate("PRVSLY_SIM_REFRESH", options.refresh_rate);
  options.later_refresh_rate = RefreshRate("PRVSLY_SIM_REFRESH_LATER", options.later_refresh_rate);
  const int rate = prvsly::ParseSettingInteger(Environment("PRVSLY_SIM_RATE"), 0);
  if (rate >= kLowestSoundRate) {
    options.sound_rate = static_cast<unsigned>(rate);
  }
  const int chunk = prvsly::ParseSettingInteger(Environment("PRVSLY_SIM_CHUNK"), 0);
  options.sound_chunk = chunk > 0 ? static_cast<unsigned>(chunk) : 0;
  if (const char *address = Environment("PRVSLY_SIM_IP")) {
    options.address = address;
  }
  options.wifi = Environment("PRVSLY_SIM_WIFI") != nullptr;
  options.live_port = prvsly::ParseSettingInteger(Environment("PRVSLY_SIM_LIVE"), 0);
  return options;
}

}  // namespace

/**
 * @brief Runs the simulator until the script, the machine or Ctrl+C ends it.
 *
 * Most ends leave through `exit()` before this returns: `0` for a script's
 * `quit`, a restart and a switch off, `1` past the frame limit.
 *
 * @return `EXIT_FAILURE`, `1`, if the simulator throws as it starts, as when
 *         the live page can't listen on its port, which it reports; `0` if
 *         the emulator returns.
 */
int main() try {
  static prvsly::desktop::Simulator simulator(OptionsFromEnvironment());  // static, as the emulator ends the program with exit()
  prvsly_next_settle_card_root();
  prvsly_next_main();
  return EXIT_SUCCESS;
} catch (const std::exception &error) {
  prvsly::desktop::Simulator::Report(error.what());
  return EXIT_FAILURE;
}
