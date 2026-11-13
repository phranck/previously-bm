/**
 * @file settings_publication.cpp
 * @brief The NeXT's settings and its display published for the admin where
 *        they changed: see `PublishSettingsIfChanged()` in
 *        `machine_internal.hpp`.
 *
 * The admin reads them on its own core (`LatestSettings()` in `state.hpp`).
 * The emulator compares what it would publish with what it published last,
 * so a tick without a change costs a reading of the settings and nothing
 * more.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"
#include "third_party/previous/src/dimension/dimension.hpp"

#include <optional>

#include <configuration.h>

namespace prvsly::machine {

namespace {

/// What the emulator published last, which only its thread touches; none
/// before the first publication.
std::optional<SettingsReading> s_Published;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one NeXT's, see above

/**
 * @brief The NeXT's settings and its display now.
 * @return The settings it starts with next, the screen's mode and slots from
 *         Previous's settings, and whether the console's NeXTdimension has
 *         its video memory and may show it.
 */
SettingsReading ReadSettings() {
  const int console = ConfigureParams.Dimension.nConsoleSlot;
  const bool present = console > 0 && nd_vram_for_slot(console) != nullptr;
  return {.next = ReadNextSettings(),
          .mode = ConfigureParams.Screen.nMode,
          .single_mode_slot = ConfigureParams.Screen.nSingleModeSlot,
          .console_slot = console,
          .dimension_present = present,
          .dimension_video_enabled = present && nd_video_enabled(console)};
}

}  // namespace

void PublishSettingsIfChanged() {
  const SettingsReading now = ReadSettings();
  if (s_Published && *s_Published == now) {
    return;
  }
  s_Published = now;
  PublishSettings(now);
}

}  // namespace prvsly::machine
