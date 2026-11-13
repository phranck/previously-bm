/**
 * @file settings_publication_test.cpp
 * @brief Tests that the emulator publishes the NeXT's settings and its
 *        display where they changed, and only then
 *        (`PublishSettingsIfChanged()` in `machine_internal.hpp`).
 *
 * Previous's settings, the NeXTdimension's video memory and the publication
 * are stand-ins the test sets and counts.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"

#include "core/testing/check.hpp"

#include <cstdint>
#include <string_view>

#include <configuration.h>

namespace {

using prvsly::machine::PublishSettingsIfChanged;
using prvsly::machine::SettingsReading;
using prvsly::test::Check;

/// What the tests report as: `"settings publication"`.
constexpr const char *kName = "settings publication";
/// The slot of the NeXTdimension that holds the console: `2`.
constexpr int kDimensionSlot = 2;
/// The disk image a drive is given: `"/disks/nextstep-3.3.img"`.
constexpr std::string_view kDiskImage = "/disks/nextstep-3.3.img";

/// The settings the NeXT starts with next, as the stand-in `ReadNextSettings()` gives them; the defaults at the start.
prvsly::machine::NextSettings s_Next;
/// The publications made; `0` at the start.
unsigned s_Publications = 0;
/// What was published last; the defaults at the start.
SettingsReading s_Published;
/// Whether the console's board has its video memory; `false` at the start.
bool s_BoardHasMemory = false;
/// Whether that memory may be shown; `false` at the start.
bool s_VideoEnabled = false;
/// The board's video memory, one word, which the stand-in points at; `0`.
std::uint32_t s_VideoMemory = 0;

/** @brief The first look publishes, a look without a change does not, and a changed drive does. */
void TestOnlyAChangeIsPublished() {
  PublishSettingsIfChanged();
  Check(s_Publications == 1 && s_Published == SettingsReading{}, kName, "the first look publishes the settings as they are");
  PublishSettingsIfChanged();
  Check(s_Publications == 1, kName, "a look without a change publishes nothing");
  Check(s_Next.drives.front().image.Set(kDiskImage), kName, "the test image fits a path");
  s_Next.drives.front().inserted = true;
  PublishSettingsIfChanged();
  Check(s_Publications == 2 && s_Published.next.drives.front().image.View() == kDiskImage, kName, "a drive changed is published");
}

/** @brief The console's NeXTdimension is published with its slot, its video memory and whether it may show it. */
void TestTheConsolesBoardIsPublished() {
  ConfigureParams.Dimension.nConsoleSlot = kDimensionSlot;
  ConfigureParams.Screen.nSingleModeSlot = kDimensionSlot;
  s_BoardHasMemory = true;
  s_VideoEnabled = true;
  PublishSettingsIfChanged();
  Check(s_Published.console_slot == kDimensionSlot && s_Published.single_mode_slot == kDimensionSlot && s_Published.dimension_present &&
            s_Published.dimension_video_enabled,
        kName, "a board with its video memory shown is published with its slot");
  s_VideoEnabled = false;
  PublishSettingsIfChanged();
  Check(s_Published.dimension_present && !s_Published.dimension_video_enabled, kName, "its video switched off is published");
  s_VideoEnabled = true;
  s_BoardHasMemory = false;
  PublishSettingsIfChanged();
  Check(!s_Published.dimension_present && !s_Published.dimension_video_enabled, kName, "a board without its video memory shows nothing");
}

}  // namespace

CNF_PARAMS ConfigureParams{};

/**
 * @brief The console board's video memory, as the test set it.
 * @param slot The board's slot.
 * @return `s_VideoMemory`'s address for the console's slot while the board has its memory; `nullptr` otherwise.
 */
extern "C" std::uint32_t *nd_vram_for_slot(int slot) { return slot == kDimensionSlot && s_BoardHasMemory ? &s_VideoMemory : nullptr; }

/**
 * @brief Whether the console board's video memory may be shown, as the test set it.
 * @param slot The board's slot.
 * @return `s_VideoEnabled` for the console's slot; `false` otherwise.
 */
extern "C" bool nd_video_enabled(int slot) { return slot == kDimensionSlot && s_VideoEnabled; }

namespace prvsly::machine {

/**
 * @brief The settings the NeXT starts with next, as the test set them.
 * @return `s_Next`.
 */
NextSettings ReadNextSettings() { return s_Next; }

/**
 * @brief Counts a publication and keeps it.
 * @param reading What was published.
 */
void PublishSettings(const SettingsReading &reading) {
  ++s_Publications;
  s_Published = reading;
}

}  // namespace prvsly::machine

/**
 * @brief Runs every settings publication test.
 * @return The check framework's result.
 */
int main() {
  TestOnlyAChangeIsPublished();
  TestTheConsolesBoardIsPublished();
  return prvsly::test::Finish();
}
