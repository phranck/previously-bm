/**
 * @file boot_front.cpp
 * @brief The boot screen on the emulator's thread: the emulated NeXT and the
 *        wordmark on a gradient over the NeXT's picture while the NeXT starts
 *        behind them.
 *
 * Every kernel and the desktop simulator show it once a run, from the NeXT's
 * first frame on (`prvsly_front_boot_frame()` in
 * `emulator/previous/machine/front_calls.h`), as phranck set it on November
 * 17, 2026 (#450), while `boot_screen` is on (`core/settings/settings.h`).
 *
 * The first frame reads the switch, how long the boot screen stands
 * (`boot_screen_seconds`), the display's size and the machine, lays
 * the boot screen out for the screen at its own pixels
 * (`core/boot/boot_layout.hpp`), resizes the device's photo and enlarges the
 * wordmark to the sizes it draws them at, draws the gradient, and starts the
 * boot screen's time. Each frame then draws the device and the wordmark at
 * how much of them shows (`core/boot/boot_fade.hpp`) where that changed, and
 * shows the picture in place of the NeXT's (`prvsly_picture_replace()`), the
 * NeXT running on behind it. Once its time is up, or with `boot_screen` off,
 * the NeXT's picture shows again and nothing more is drawn.
 *
 * A screen shows nothing for a while after the display changed its mode, as
 * the kernel changes it as the emulator starts: next4's showed none of a
 * boot screen in 1.3 s after one. So its time starts no earlier than
 * `kModeSettleSeconds` after a change, and until then the gradient shows
 * alone.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/front_calls.h"

#include "core/boot/boot_fade.hpp"
#include "core/boot/boot_layout.hpp"
#include "core/memory/heap_array.hpp"
#include "core/memory/span_at.hpp"
#include "core/next/next_choices.hpp"
#include "core/picture/resample.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/next_settings.hpp"
#include "host/clock.h"
#include "host/log.h"
#include "host/picture.h"
#include "host/settings.h"
#include "interface/boot/boot_picture.hpp"
#include "interface/boot/boot_settings.hpp"
#include "interface/nextstep/canvas.hpp"

#include "prvsly_boot_photos.hpp"
#include "prvsly_kit_pictures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>

namespace {

namespace boot = prvsly::boot;

/// The color round the picture, RGB565: black. The picture fills the
/// screen, so none of it shows.
constexpr std::uint16_t kBlack = 0;
/// The digits of a time the log hears after its point: `2`.
constexpr unsigned kSecondsDecimals = 2;
/// How long after the display changed its mode the boot screen's time
/// starts at the earliest: `3.0` seconds. A screen shows nothing while it
/// takes up a new mode; next4's showed none of a boot screen that began
/// 1.3 s after the kernel's change, and a TV can take longer.
constexpr double kModeSettleSeconds = 3.0;
/// How much of the parts was drawn before they are drawn at all: `-1`,
/// which no share is, so the first frame draws them.
constexpr double kNothingDrawn = -1.0;

static_assert(prvsly::kit::kNextcubePhoto.height >= boot::kCubeSide,
              "the cube's photo is kept at least as large as the screen it is set for draws it");
static_assert(prvsly::kit::kNextstationPhoto.width >= boot::kStationSide,
              "the station's photo is kept at least as large as the screen it is set for draws it");

/** @brief Where the boot screen stands in its run; only the emulator's
 *         thread touches it. */
enum class Stage : std::uint8_t {
  NotStarted,  ///< Before the NeXT's first frame: the default.
  Showing,     ///< From then until its time is up.
  Done,        ///< Afterwards, or off from the start: nothing more is drawn.
};

/** @brief One of the parts laid over the gradient, as the boot screen keeps
 *         it. */
struct KeptPart {
  /// Its pixels at the size it is drawn, premultiplied; empty until
  /// started.
  prvsly::HeapArray<av::FinePixel> pixels;
  /// The gradient under it (`boot::BackdropUnder()`); empty until started.
  prvsly::HeapArray<av::FineColor> under;
};

/** @brief The boot screen's state. */
struct BootScreen {
  /// Where it stands; `Stage::NotStarted` at the start.
  Stage stage = Stage::NotStarted;
  /// Its times; the defaults, its stand `boot_screen_seconds`'s once started
  /// (`boot::BootScreenSeconds()`).
  boot::Fade fade;
  /// Where its parts stand on the screen; nothing until started.
  boot::Layout layout;
  /// The picture's columns and rows, the screen's; `0` until started.
  int width = 0;
  int height = 0;  ///< Likewise.
  /// When its time starts, in seconds (`prvsly_time()`): its first frame, or
  /// `kModeSettleSeconds` after the display's last change of mode where that
  /// is later; `0` until started.
  double started = 0.0;
  /// How much of the parts the picture shows, `0` to `1`; `kNothingDrawn`
  /// until they are drawn.
  double drawn = kNothingDrawn;
  /// The picture, `width` times `height` pixels, RGB565; empty until started.
  prvsly::HeapArray<std::uint16_t> pixels;
  KeptPart device;    ///< The device's photo.
  KeptPart wordmark;  ///< The wordmark.
};

/// The boot screen.
BootScreen s_Boot;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one boot screen, see above

/**
 * @brief The size of one of the kit's pictures.
 * @param picture The picture.
 * @return Its columns and rows.
 */
boot::Size SizeOf(const prvsly::kit::Picture &picture) { return {.width = picture.width, .height = picture.height}; }

/**
 * @brief One of the kit's pictures as a picture to resize.
 * @param picture The picture.
 * @return The same pixels.
 */
av::ArgbPicture ArgbOf(const prvsly::kit::Picture &picture) {
  return {.width = picture.width, .height = picture.height, .pixels = picture.pixels};
}

/**
 * @brief The device the NeXT is, as Previous runs it now.
 * @return The device of its board (`boot::DeviceOf()`).
 */
boot::Device RunningDevice() {
  const std::size_t machine = std::min(prvsly::machine::ReadNextSettings().machine, prvsly::next::kMachines.size() - 1);
  return boot::DeviceOf(prvsly::At(std::span{prvsly::next::kMachines}, machine).model);
}

/**
 * @brief Gives the NeXT's picture back and frees what the boot screen
 *        held; nothing is drawn from then on. The log hears
 *        `"boot screen gone after "` and the seconds it stood, where it
 *        stood at all.
 */
void Finish() {
  if (s_Boot.stage == Stage::Showing) {
    prvsly::TextLine line;
    line << "boot screen gone after " << prvsly::Fixed{.value = prvsly_time() - s_Boot.started, .decimals = kSecondsDecimals}
         << " s";
    prvsly_log(line.CString());
  }
  prvsly_picture_replace(nullptr, 0, 0, 0);
  s_Boot.pixels.Reset();
  for (KeptPart *part : {&s_Boot.device, &s_Boot.wordmark}) {
    part->pixels.Reset();
    part->under.Reset();
  }
  s_Boot.stage = Stage::Done;
}

/**
 * @brief Keeps a part at the size its box says, with the gradient under it.
 * @param part Where it is kept.
 * @param box Its box.
 * @param backdrop The gradient, prepared for the screen.
 * @param make Fills its pixels, given room for them; `false` where it can't.
 * @return `true` once the part is kept; `false` without the memory or where
 *         @p make can't, which the caller logs.
 */
template <typename Make>
bool Keep(KeptPart &part, const boot::Box &box, const boot::Backdrop &backdrop, Make make) {
  const std::size_t pixels = static_cast<std::size_t>(box.width) * static_cast<std::size_t>(box.height);
  if (!part.pixels.Allocate(pixels) || !part.under.Allocate(pixels) || !make(part.pixels.Span())) {
    return false;
  }
  boot::BackdropUnder(backdrop, box, part.under.Span());
  return true;
}

/**
 * @brief Reads the switch and how long the boot screen stands, lays the boot
 *        screen out for the display, keeps
 *        its parts, draws the gradient and sets when its time starts.
 * @param mode_changed When the display last changed its mode, in seconds;
 *        `0` if it never did.
 * @return `true` to show the boot screen; `false` with `boot_screen` off,
 *         without a display, or without the memory for its picture or a
 *         part, which the log hears.
 */
bool Start(double mode_changed) {
  if (!boot::BootScreenOn()) {
    return false;
  }
  s_Boot.fade.stand = static_cast<double>(boot::BootScreenSeconds());
  int screen_width = 0;
  int screen_height = 0;
  prvsly_display_size(&screen_width, &screen_height);
  if (screen_width < 1 || screen_height < 1) {
    return false;
  }
  const double began = prvsly_time();
  const boot::Device device = RunningDevice();
  const prvsly::kit::Picture &photo = device == boot::Device::Station ? prvsly::kit::kNextstationPhoto : prvsly::kit::kNextcubePhoto;
  const prvsly::kit::Picture &wordmark = prvsly::kit::kWordmarkX3;
  s_Boot.width = screen_width;
  s_Boot.height = screen_height;
  s_Boot.layout = boot::LayOut({.width = screen_width, .height = screen_height}, device, SizeOf(photo), SizeOf(wordmark));
  const boot::Box device_box = s_Boot.layout.device;
  const av::ArgbPicture photo_pixels = ArgbOf(photo);
  const av::ArgbPicture wordmark_pixels = ArgbOf(wordmark);
  const int wordmark_scale = s_Boot.layout.wordmark_scale;
  boot::Backdrop backdrop;
  if (!backdrop.Prepare(s_Boot.layout) ||
      !s_Boot.pixels.Allocate(static_cast<std::size_t>(screen_width) * static_cast<std::size_t>(screen_height)) ||
      !Keep(s_Boot.device, device_box, backdrop,
            [photo_pixels, device_box](std::span<av::FinePixel> pixels) {
              return av::Resample(photo_pixels, pixels, device_box.width, device_box.height);
            }) ||
      !Keep(s_Boot.wordmark, s_Boot.layout.wordmark, backdrop,
            [wordmark_pixels, wordmark_scale](std::span<av::FinePixel> pixels) {
              return av::Enlarge(wordmark_pixels, wordmark_scale, pixels);
            })) {
    prvsly_log("boot screen: no memory for its picture");
    return false;
  }
  prvsly::nextstep::Canvas canvas{s_Boot.pixels.Span(), {.width = screen_width, .height = screen_height, .pitch = screen_width}};
  boot::DrawBackdrop(canvas, backdrop);
  const double now = prvsly_time();
  s_Boot.started = mode_changed > 0.0 ? std::max(now, mode_changed + kModeSettleSeconds) : now;
  s_Boot.drawn = kNothingDrawn;
  prvsly::TextLine line;
  line << "boot screen of the " << (device == boot::Device::Station ? std::string_view{"station"} : std::string_view{"cube"})
       << ", " << device_box.width << 'x' << device_box.height << " on " << screen_width << 'x' << screen_height << ", drawn in "
       << prvsly::Fixed{.value = now - began, .decimals = kSecondsDecimals} << " s, after "
       << prvsly::Fixed{.value = s_Boot.started - now, .decimals = kSecondsDecimals} << " s for the display, standing "
       << prvsly::Fixed{.value = s_Boot.fade.stand, .decimals = kSecondsDecimals} << " s";
  prvsly_log(line.CString());
  return true;
}

/**
 * @brief Draws the device and the wordmark at how much of them shows.
 * @param shown The share, `0` to `1`.
 */
void DrawParts(double shown) {
  prvsly::nextstep::Canvas canvas{s_Boot.pixels.Span(), {.width = s_Boot.width, .height = s_Boot.height, .pitch = s_Boot.width}};
  boot::DrawPart(canvas, {.box = s_Boot.layout.device, .pixels = s_Boot.device.pixels.Span(), .under = s_Boot.device.under.Span()},
                 shown);
  boot::DrawPart(canvas,
                 {.box = s_Boot.layout.wordmark, .pixels = s_Boot.wordmark.pixels.Span(), .under = s_Boot.wordmark.under.Span()},
                 shown);
  s_Boot.drawn = shown;
}

}  // namespace

namespace prvsly::boot {

bool BootScreenOn() { return prvsly_boot_screen_on(prvsly_setting_text(PRVSLY_SETTING_BOOT_SCREEN, nullptr)); }

int BootScreenSeconds() {
  return prvsly_boot_screen_seconds(
      prvsly_setting_int(PRVSLY_SETTING_BOOT_SCREEN_SECONDS, PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT));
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
  // Before its time starts, the gradient alone.
  const std::optional<double> shown = boot::ShownAt(prvsly_time() - s_Boot.started, s_Boot.fade);
  if (!shown) {
    Finish();
    return;
  }
  if (*shown != s_Boot.drawn) {
    DrawParts(*shown);
  }
  // Asked for again every frame, which changes nothing while it shows, so it
  // shows again after the Control Board took the display for a while.
  prvsly_picture_replace(s_Boot.pixels.Span().data(), s_Boot.width, s_Boot.height, kBlack);
}

}  // extern "C"
