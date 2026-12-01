/**
 * @file screen_calls.cpp
 * @brief Previous's screen calls, and the NeXT's display copied to the
 *        frame buffer (`next_screen.h`).
 *
 * Previous's SDL front end shows the display in a window of its own and
 * converts it on a thread; here the front end has it copied once each
 * display refresh, and the display is the NeXT's alone: there is no window
 * to enter or leave, no title, and the mouse always belongs to the NeXT.
 * While a NeXTdimension's picture is the console, the cube's own display is
 * copied beside it into a second frame buffer, for a second screen.
 * Only the calls something that is built makes are here. Previous's
 * status bar is not shown either (`status_bar.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/screen/dimension_rows.hpp"
#include "emulator/previous/screen/next_screen.h"
#include "emulator/previous/screen/screen_copy.hpp"
#include "third_party/previous/src/dimension/dimension.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

#include <configuration.h>
#include <screen.h>
#include <statusbar.h>
extern "C" {
#include <video.h>
}

/// The NeXT's video memory, which Previous allocates as it sets up the
/// NeXT's memory (`memory_init` in its `cpu/memory.c`); `nullptr` before.
/// Previous's `cpu/memory.h` declares it, but brings the whole CPU core with
/// it.
extern "C" std::uint8_t *NEXTVideo;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above

namespace {

/// The video memory Previous gives a monochrome machine: `0x40000` bytes,
/// 256 KiB (`NEXT_VRAM_ALLOC` in its `cpu/memory.c`). The copy reads this
/// much of `NEXTVideo` where Previous's `bColor` is `false`.
constexpr std::size_t kGreyVideoBytes = 0x40000;
/// The video memory it gives a colour one: `0x200000` bytes, 2 MiB
/// (`NEXT_VRAM_COLOR_ALLOC`), read where `bColor` is `true`.
constexpr std::size_t kColorVideoBytes = 0x200000;

/// The copies to the frame buffer; only the emulator's thread makes them.
prvsly::ScreenCopy s_Copy;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one display, see above
/// The copies of the cube's own display to the second frame buffer while a
/// NeXTdimension's picture is the console; only the emulator's thread makes
/// them.
prvsly::ScreenCopy s_CubeCopy;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the cube's display, see above
/// The slot last copied from, so a monitor change never reuses its pixels.
int s_LastSlot = -1;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): only the emulator's thread changes it
/// The video memory of one NeXTdimension: `0x400000` bytes, 4 MiB.
constexpr std::size_t kDimensionVideoBytes = 0x400000;

/**
 * @brief The cube's own video memory, as the NeXT shows it now.
 * @param format Where its format goes: colour and Turbo from Previous's
 *        `bColor` and `bTurbo`.
 * @return `NEXTVideo`, `kColorVideoBytes` or `kGreyVideoBytes` of it; empty
 *         before Previous allocates it and while its video is off
 *         (`Video_Enabled()`).
 */
std::span<const std::uint8_t> CubeVideo(prvsly::VideoFormat &format) {
  const bool color = ConfigureParams.System.bColor;
  format.color = color;
  format.turbo = ConfigureParams.System.bTurbo;
  if (NEXTVideo == nullptr || !Video_Enabled()) {
    return {};
  }
  return std::span{NEXTVideo, color ? kColorVideoBytes : kGreyVideoBytes};
}

/**
 * @brief Gives a copy its frame buffer.
 * @param copy The copy.
 * @param pixels The frame buffer, `nullptr` for none.
 * @param pitch Its pixels a line; less than `PRVSLY_NEXT_SCREEN_WIDTH` for
 *        none.
 */
void AttachCopy(prvsly::ScreenCopy &copy, std::uint16_t *pixels, int pitch) {
  if (pixels == nullptr || pitch < PRVSLY_NEXT_SCREEN_WIDTH) {
    copy.Attach({}, 0);
    return;
  }
  const auto pitch_pixels = static_cast<std::size_t>(pitch);
  copy.Attach(std::span{pixels, pitch_pixels * prvsly::kNextScreenHeight}, pitch_pixels);
}

}  // namespace

// Previous's screen.h declares these, and its grab.c, tablet.c, change.c,
// dialog.c, shortcut.c and debugui.c read them; Previous's own type for
// each is kept.

/// The display's width for Previous's screenshots (`grab.c`):
/// `PRVSLY_NEXT_SCREEN_WIDTH`, `1120`.
const int NeXT_SCRN_W = PRVSLY_NEXT_SCREEN_WIDTH;
/// Its height for them: `PRVSLY_NEXT_SCREEN_HEIGHT`, `832`.
const int NeXT_SCRN_H = PRVSLY_NEXT_SCREEN_HEIGHT;
/// Whether the mouse is the NeXT's: always `true` here. Previous's shortcut
/// for the mouse would turn it over (`shortcut.c`), and
/// `Screen_SetMouseGrab()` does nothing with it.
volatile bool bGrabMouse = true;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above
/// Whether the display is the NeXT's alone: always `true` here. Previous
/// writes it into its `bFullScreen` setting as it applies a change or shows
/// its dialog (`change.c`, `dialog.c`), and its debugger and shortcuts ask
/// it before they leave the full screen (`debugui.c`, `shortcut.c`).
volatile bool bInFullScreen = true;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above
/// The display's width for Previous's tablet (`tablet.c`), which cuts a pen
/// position to it and scales it to the tablet's width, and for its
/// screenshots: `PRVSLY_NEXT_SCREEN_WIDTH`, `1120`, never changed.
int screen_w = PRVSLY_NEXT_SCREEN_WIDTH;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above
/// Its height for them: `PRVSLY_NEXT_SCREEN_HEIGHT`, `832`, never changed.
int screen_h = PRVSLY_NEXT_SCREEN_HEIGHT;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above

extern "C" {

/** @brief Nothing: the display is the NeXT's alone already. Previous calls
 *         it as it applies a change that asks for the full screen
 *         (`change.c`). */
void Screen_EnterFullScreen() {}

/** @brief Nothing: there is no window to go back to. Previous calls it as
 *         it applies a change whose `bFullScreen` is `false` (`change.c`),
 *         and from its debugger (`debugui.c`). */
void Screen_ReturnFromFullScreen() {}

/** @brief Nothing: the mouse is always the NeXT's, whether Previous asks
 *         for it with `true` or lets it go with `false` (`debugui.c`). */
void Screen_SetMouseGrab(bool /*grab*/) {}

/** @brief Nothing: there is no window to show. Previous's `dialog.c` calls
 *         it. */
void Screen_ShowMainWindow() {}

/** @brief Nothing: there is no title. Previous's shortcuts call it
 *         (`shortcut.c`). */
void Screen_TitlebarChanged() {}

/**
 * @brief A message for the status bar, which goes to the log.
 * @param msg The message, as `Statusbar_AddMessage()` takes it: `NULL` or
 *        empty logs nothing. Previous's debugger sends
 *        `"M68K Console Debugger"` (`debugui.c`).
 * @param msecs How long the status bar would show it, which nothing uses.
 */
void Screen_StatusbarMessage(const char *msg, uint32_t msecs) {
  Statusbar_AddMessage(msg, msecs);
}

/** @brief Nothing: the status bar is not shown. Previous calls it at each
 *         vertical blank (`Video_VBL_Handler` in `video.c`). */
void Screen_StatusbarUpdate() {}

/** @brief The machine changed or was reset: the display is copied whole
 *         next time. Previous calls it at each cold reset (`reset.c`) and
 *         after a change of the screen's settings (`change.c`). */
void Screen_Reset() {
  s_LastSlot = -1;
  s_Copy.Invalidate();
  s_CubeCopy.Invalidate();
}

void prvsly_next_screen_attach(uint16_t *pixels, int pitch) {
  s_LastSlot = -1;
  AttachCopy(s_Copy, pixels, pitch);
}

int prvsly_next_screen_copy(int force) {
  const int slot = ConfigureParams.Screen.nSingleModeSlot;
  const bool changed_slot = slot != s_LastSlot;
  std::span<const std::uint8_t> video;
  prvsly::VideoFormat format{};
  if (slot > 0) {
    const std::uint32_t *vram = nd_vram_for_slot(slot);
    if (vram != nullptr && nd_video_enabled(slot)) {
      // Previous exposes VRAM as words, while the converter reads their BGRA bytes in memory order.
      video = std::span{reinterpret_cast<const std::uint8_t *>(vram), kDimensionVideoBytes};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    }
    format.dimension = true;
  } else {
    video = CubeVideo(format);
  }
  // A NeXTdimension's rows are converted where they were stored into; the
  // NeXT's own display is compared line by line.
  const bool copied =
      s_Copy.Copy(video, format, force != 0 || changed_slot, format.dimension ? &prvsly::DimensionRows() : nullptr);
  s_LastSlot = slot;
  return copied ? 1 : 0;
}

void prvsly_next_screen_redraw_rows(int first, int count) {
  s_Copy.RedrawRows(first > 0 ? static_cast<std::size_t>(first) : 0, count > 0 ? static_cast<std::size_t>(count) : 0);
}

void prvsly_next_cube_screen_attach(uint16_t *pixels, int pitch) { AttachCopy(s_CubeCopy, pixels, pitch); }

int prvsly_next_cube_screen_copy(int force) {
  prvsly::VideoFormat format{};
  // While slot 0 is shown, the cube's display is the console picture itself,
  // and the second picture stays black.
  const std::span<const std::uint8_t> video =
      ConfigureParams.Screen.nSingleModeSlot > 0 ? CubeVideo(format) : std::span<const std::uint8_t>{};
  return s_CubeCopy.Copy(video, format, force != 0) ? 1 : 0;
}

int prvsly_next_dimension_shown(void) { return ConfigureParams.Screen.nSingleModeSlot > 0 ? 1 : 0; }

}  // extern "C"
