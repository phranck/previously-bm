/**
 * @file boot_front.cpp
 * @brief The boot screen on the emulator's thread: the board and the
 *        wordmark over the NeXT's picture while the NeXT starts behind them.
 *
 * Every kernel and the desktop simulator show it once a run, from the NeXT's
 * first frame on (`prvsly_front_boot_frame()` in
 * `emulator/previous/machine/front_calls.h`), as phranck set it on November
 * 1, 2026 (`docs/f12-mockup/boot.html`): off, still or animated as
 * `boot_screen` says, standing for `boot_screen_time`
 * (`core/settings/settings.h`).
 *
 * The first frame reads the settings, the display's size and the board, and
 * starts the boot screen's time; each frame draws the picture for the time
 * since then and shows it in place of the NeXT's (`prvsly_picture_replace()`),
 * the NeXT running on behind it. Once its time is up, or with `boot_screen`
 * off, the NeXT's picture shows again and nothing more is drawn.
 *
 * The picture is laid out for a screen about `kLaidOutRows` tall, next4's
 * `600` among them, where phranck set it: a taller screen draws it at the
 * whole multiple that keeps it about that tall, `2` on `1080` rows.
 *
 * A screen shows nothing for a while after the display changed its mode, as
 * the kernel changes it as the emulator starts: next4's showed none of the
 * board's flight in 1.3 s after one. So its time starts no earlier than
 * `kModeSettleSeconds` after a change, and until then it shows its first
 * frame, black.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "core/boot/boot_motion.hpp"
#include "core/boot/boot_trail.hpp"
#include "core/memory/heap_array.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"
#include "host/clock.h"
#include "host/log.h"
#include "host/picture.h"
#include "host/settings.h"
#include "host/system.h"
#include "interface/boot/boot_picture.hpp"
#include "interface/boot/boot_settings.hpp"
#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/pictures.hpp"

#include "prvsly_kit_pictures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace {

using prvsly::boot::Frame;

/// The rows the boot screen is laid out for: `540`. A screen drawn at a
/// whole multiple of it shows it as large as next4's 600 rows do.
constexpr int kLaidOutRows = 540;
/// The black round the picture, RGB565.
constexpr std::uint16_t kBlack = 0;
/// The digits of a time the log hears after its point: `2`.
constexpr unsigned kSecondsDecimals = 2;
/// How long after the display changed its mode the boot screen's time
/// starts at the earliest: `3.0` seconds. A screen shows nothing while it
/// takes up a new mode; next4's showed none of the board's flight in, which
/// began 1.3 s after the kernel's change, and a TV can take longer.
constexpr double kModeSettleSeconds = 3.0;

/** @brief Where the boot screen stands in its run; only the emulator's
 *         thread touches it. */
enum class Stage {
  NotStarted,  ///< Before the NeXT's first frame: the default.
  Showing,     ///< From then until its time is up.
  Done,        ///< Afterwards, or off from the start: nothing more is drawn.
};

/** @brief The boot screen's state. */
struct BootScreen {
  /// Where it stands; `Stage::NotStarted` at the start.
  Stage stage = Stage::NotStarted;
  /// What it shows, as `boot_screen` says; animated, the default, at the start.
  enum prvsly_boot_screen kind = PRVSLY_BOOT_ANIMATED;
  /// How it moves; the defaults, and `boot_screen_time`, once started.
  prvsly::boot::Motion motion;
  /// The picture's columns and rows, the screen's divided by the multiple
  /// it is drawn at; `0` until started.
  int width = 0;
  int height = 0;  ///< Likewise.
  /// When its time starts, in seconds (`prvsly_time()`): its first frame, or
  /// `kModeSettleSeconds` after the display's last change of mode where that
  /// is later; `0` until started.
  double started = 0.0;
  /// The picture, `width` times `height` pixels, RGB565; empty until started.
  prvsly::HeapArray<std::uint16_t> pixels;
  /// The board's streaks (`prvsly::boot::Trail()`); empty until started, and
  /// without the memory for them, which leaves the streaks out.
  prvsly::HeapArray<std::uint32_t> trail;
  /// The board's drawing at the boot screen's size; the Pi 5's at the start.
  const prvsly::kit::Picture *board = &prvsly::kit::kBoardPi5X2;
};

/// The boot screen.
BootScreen s_Boot;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one boot screen, see above

/** @brief Gives the NeXT's picture back and frees what the boot screen
 *         held; nothing is drawn from then on. The log hears
 *         `"boot screen gone after "` and the seconds it stood, where it
 *         stood at all. */
void Finish() {
  if (s_Boot.stage == Stage::Showing) {
    prvsly::TextLine line;
    line << "boot screen gone after " << prvsly::Fixed{.value = prvsly_time() - s_Boot.started, .decimals = kSecondsDecimals}
         << " s";
    prvsly_log(line.CString());
  }
  prvsly_picture_replace(nullptr, 0, 0, 0);
  s_Boot.pixels.Reset();
  s_Boot.trail.Reset();
  s_Boot.stage = Stage::Done;
}

/**
 * @brief Reads the settings, sizes the picture to the display, makes the
 *        board's streaks and sets when its time starts.
 * @param mode_changed When the display last changed its mode, in seconds;
 *        `0` if it never did.
 * @return `true` to show the boot screen; `false` with `boot_screen` off,
 *         without a display, or without the memory for its picture, which
 *         the log hears.
 */
bool Start(double mode_changed) {
  const prvsly::boot::BootSettings settings = prvsly::boot::ReadBootSettings();
  s_Boot.kind = settings.kind;
  s_Boot.motion.time = settings.time;
  if (s_Boot.kind == PRVSLY_BOOT_NONE) {
    return false;
  }
  int screen_width = 0;
  int screen_height = 0;
  prvsly_display_size(&screen_width, &screen_height);
  if (screen_width < 1 || screen_height < 1) {
    return false;
  }
  const int multiple = std::max(1, screen_height / kLaidOutRows);
  s_Boot.width = screen_width / multiple;
  s_Boot.height = screen_height / multiple;
  if (!s_Boot.pixels.Allocate(static_cast<std::size_t>(s_Boot.width) * static_cast<std::size_t>(s_Boot.height))) {
    prvsly_log("boot screen: no memory for its picture");
    return false;
  }
  s_Boot.board = &prvsly::nextstep::BoardPicture(prvsly_which_board(), prvsly::nextstep::BoardSize::Boot);
  if (!prvsly::boot::Trail(s_Boot.board->pixels, s_Boot.board->width, s_Boot.board->height, s_Boot.trail)) {
    prvsly_log("boot screen: no memory for the board's streaks");
  }
  const double now = prvsly_time();
  s_Boot.started = mode_changed > 0.0 ? std::max(now, mode_changed + kModeSettleSeconds) : now;
  prvsly::TextLine line;
  line << "boot screen " << prvsly_boot_screen_value(s_Boot.kind) << " for "
       << prvsly::Fixed{.value = s_Boot.motion.time, .decimals = kSecondsDecimals} << " s, " << s_Boot.width << 'x'
       << s_Boot.height << " at " << multiple << ", after "
       << prvsly::Fixed{.value = s_Boot.started - now, .decimals = kSecondsDecimals} << " s for the display";
  prvsly_log(line.CString());
  return true;
}

}  // namespace

namespace prvsly::boot {

BootSettings ReadBootSettings() {
  return {.kind = prvsly_boot_screen(prvsly_setting_text(PRVSLY_SETTING_BOOT_SCREEN, PRVSLY_SETTING_BOOT_SCREEN_DEFAULT)),
          .time = prvsly_boot_screen_time(prvsly_setting_real(PRVSLY_SETTING_BOOT_SCREEN_TIME, PRVSLY_SETTING_BOOT_SCREEN_TIME_DEFAULT))};
}

}  // namespace prvsly::boot

extern "C" {

int prvsly_front_boot_showing(void) { return s_Boot.stage == Stage::Showing ? 1 : 0; }

void prvsly_front_boot_frame(double mode_changed) {
  if (s_Boot.stage == Stage::Done) {
    return;
  }
  if (s_Boot.stage == Stage::NotStarted) {
    if (!Start(mode_changed)) {
      Finish();
      return;
    }
    s_Boot.stage = Stage::Showing;
  }
  const prvsly::kit::Picture &board = *s_Boot.board;
  const prvsly::kit::Picture trail{.width = prvsly::boot::kTrailWidths * board.width, .height = board.height, .pixels = s_Boot.trail.Span()};
  // Before its time starts, its first frame, which is black.
  const std::optional<Frame> frame =
      prvsly::boot::FrameAt(s_Boot.kind, std::max(0.0, prvsly_time() - s_Boot.started), s_Boot.motion,
                            {.screen_width = s_Boot.width, .board_width = board.width, .reach = s_Boot.trail.Empty() ? 0 : board.width});
  if (!frame) {
    Finish();
    return;
  }
  prvsly::nextstep::Canvas canvas{s_Boot.pixels.Span(), {.width = s_Boot.width, .height = s_Boot.height, .pitch = s_Boot.width}};
  prvsly::boot::DrawFrame(canvas, {.board = &board, .trail = s_Boot.trail.Empty() ? nullptr : &trail, .wordmark = &prvsly::kit::kWordmarkX3},
                          *frame);
  // Asked for again every frame, which changes nothing while it shows, so it
  // shows again after the F12 menu took the display for a while.
  prvsly_picture_replace(s_Boot.pixels.Span().data(), s_Boot.width, s_Boot.height, kBlack);
}

}  // extern "C"
