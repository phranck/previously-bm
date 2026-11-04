/**
 * @file timing.hpp
 * @brief A video mode's timings and size, and whether two timings are the
 *        same mode or a pixel valve can run one.
 *
 * The CTA-861 modes the kernel knows (`video_modes.hpp`) and the detailed
 * timings a display's EDID lists (`edid.hpp`) are both timings.
 *
 * Source: Linux, `drivers/gpu/drm/vc4/vc4_hdmi.c`,
 * `vc4_hdmi_encoder_mode_valid()`: a pixel valve taking two pixels a clock
 * runs no odd horizontal timing.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_HDMI_TIMING_HPP_
#define PRVSLY_CORE_HDMI_TIMING_HPP_

#include <cstdint>

namespace kms {

/// How far apart two pixel clocks may be and still be the same mode's:
/// less than 1 kHz. A mode the firmware set is known only by its nominal
/// clock. `SameMode()` uses it, so a mode asked for within it of the running
/// one counts as already running: the display core then only sets the
/// sound's clock (`DisplayCore::MatchRate` in
/// `boards/raspberry-pi/display/display_core.hpp`, and
/// `HdmiModeSetter::KeepSizeMatchRate` in `mode_setter.cpp`). A larger value
/// takes modes further apart as one, and a smaller one sets a mode again
/// that already runs.
constexpr std::uint32_t kSameClockHz = 1000;

/**
 * @brief A video mode's timings.
 *
 * Every field is `0` or `false` by default, a timing of no mode. The mode
 * setter writes the sizes into the HDMI core's timing registers
 * (`WriteHdmiTimings` in `boards/raspberry-pi/display/hdmi.cpp`) and the
 * pixel valve's (`HdmiModeSetter::SetPixelValve` in `mode_setter.cpp`), the
 * horizontal ones divided by the pixels the pixel valve takes a clock.
 */
struct Timing {
  /// Its CTA-861 video identification code: `4`, `16`, `19` or `31` for the
  /// modes the kernel knows (`kModes` in `video_modes.cpp`), and `0`, the
  /// default, for any other mode. `ReadTiming` in `edid.cpp` sets it through
  /// `CtaVic()`. A code other than `0` goes into the AVI InfoFrame with a
  /// 16:9 picture, and `0` with no picture aspect (`AviInfoFrame()`). The
  /// log names a code other than `0` (`ModeText` in
  /// `boards/raspberry-pi/display/log_source.hpp`). A preferred mode with
  /// `0` runs as the display names it (`RequestedMode()`).
  std::uint8_t vic = 0;
  /// The pixel clock in hertz, which is also the TMDS character rate; `0` by
  /// default. An EDID gives it in steps of 10 kHz up to 655.35 MHz, and the
  /// known modes run at 74.25 MHz or 148.5 MHz. The mode setter refuses
  /// `0` and anything above 340 MHz (`kScramblingHz` in `tmds.hpp`), sets
  /// the HDMI clocks and the PHY from it (`RaiseHdmiClocks` in `hdmi.cpp`,
  /// `ModeSetter::SetPhy`), and the sound's CTS (`UpdateAudioClock`).
  std::uint32_t pixel_hz = 0;
  /// Active pixels a line, from `0`; `0` by default. The HVS channel's
  /// width (`StartChannel` in `HdmiModeSetter::Apply`), and the width
  /// `ChooseMode()` keeps.
  unsigned h_active = 0;
  /// Horizontal front porch, in pixels, from `0`; `0` by default.
  unsigned h_front = 0;
  /// Horizontal sync, in pixels, from `0`; `0` by default.
  unsigned h_sync = 0;
  /// Horizontal back porch, in pixels, from `0`; `0` by default.
  unsigned h_back = 0;
  /// Active lines, from `0`; `0` by default. The HVS channel's height, and
  /// the height `ChooseMode()` keeps.
  unsigned v_active = 0;
  /// Vertical front porch, in lines, from `0`; `0` by default.
  unsigned v_front = 0;
  /// Vertical sync, in lines, from `0`; `0` by default.
  unsigned v_sync = 0;
  /// Vertical back porch, in lines, from `0`; `0` by default.
  unsigned v_back = 0;
  /// `true` if the horizontal sync is active high, `false`, the default, if
  /// active low. `true` sets `hdmi::HorzAHsyncPositive` in the HDMI core's
  /// `HORZA` (`WriteHdmiTimings`), and `false` sets `hdmi::VidHsyncLow` in
  /// its video control (`StartVideo` in `hdmi.cpp`).
  bool h_positive = false;
  /// `true` if the vertical sync is active high, `false`, the default, if
  /// active low. `true` sets `hdmi::HorzAVsyncPositive`, and `false` sets
  /// `hdmi::VidVsyncLow`, in the same places as `h_positive`.
  bool v_positive = false;

  /**
   * @brief A line's pixels, blanking included.
   * @return The horizontal total: the four horizontal fields added, from
   *         `0`.
   */
  [[nodiscard]] constexpr unsigned HTotal() const { return h_active + h_front + h_sync + h_back; }

  /**
   * @brief A frame's lines, blanking included.
   * @return The vertical total: the four vertical fields added, from `0`.
   */
  [[nodiscard]] constexpr unsigned VTotal() const { return v_active + v_front + v_sync + v_back; }

  /**
   * @brief The frames a second.
   *
   * `ChooseMode()` compares it with the frame rate asked for, and the log
   * shows it with each mode.
   *
   * @return The refresh rate, the pixel clock over both totals; `0` for a
   *         timing whose horizontal or vertical total is `0`.
   */
  [[nodiscard]] constexpr double Refresh() const {
    const unsigned columns = HTotal();
    const unsigned lines = VTotal();
    if (columns == 0 || lines == 0) {
      return 0.0;
    }
    return static_cast<double>(pixel_hz) / columns / lines;
  }
};

/**
 * @brief A mode's or a picture's size, in pixels.
 *
 * The HVS channel's mode (`HvsChannel` in
 * `boards/raspberry-pi/display/hvs_channel.hpp`), the firmware's framebuffer
 * (`FramebufferScreen` in `boards/raspberry-pi/picture/framebuffer_screen.hpp`),
 * the screen a view is placed on (`PlaceView()` in
 * `core/picture/view_layout.hpp`) and a picture's source and shown size
 * (`PictureLayout` in `core/picture/picture.hpp`) are sizes.
 */
struct Size {
  unsigned width = 0;            ///< Pixels a line, from `0`; `0` by default.
  unsigned height = 0;           ///< Lines, from `0`; `0` by default.
};

/**
 * @brief Whether two timings have the same sizes and sync polarities.
 *
 * `CtaVic()` finds a known mode through it.
 *
 * @param first One timing, any.
 * @param second The other, any.
 * @return `true` if they differ at most in their pixel clocks and VICs,
 *         `false` otherwise.
 */
[[nodiscard]] constexpr bool SameShape(const Timing &first, const Timing &second) {
  return first.h_active == second.h_active && first.h_front == second.h_front && first.h_sync == second.h_sync &&
         first.h_back == second.h_back && first.v_active == second.v_active && first.v_front == second.v_front &&
         first.v_sync == second.v_sync && first.v_back == second.v_back && first.h_positive == second.h_positive &&
         first.v_positive == second.v_positive;
}

/**
 * @brief Whether two timings are the same mode.
 *
 * The display core and the mode setter keep the running mode, and only set
 * the sound's clock for it, when the mode asked for is the same
 * (`DisplayCore::MatchRate`, `HdmiModeSetter::KeepSizeMatchRate`).
 *
 * @param first One timing, any.
 * @param second The other, any.
 * @return `true` for the same shape with pixel clocks less than
 *         `kSameClockHz` apart, `false` otherwise; the VIC doesn't count.
 */
[[nodiscard]] constexpr bool SameMode(const Timing &first, const Timing &second) {
  const std::uint32_t apart =
      first.pixel_hz > second.pixel_hz ? first.pixel_hz - second.pixel_hz : second.pixel_hz - first.pixel_hz;
  return SameShape(first, second) && apart < kSameClockHz;
}

/**
 * @brief Whether a pixel valve can run a timing.
 *
 * The mode setter refuses a mode for which this is `false`
 * (`HdmiModeSetter::CanRun` in `boards/raspberry-pi/display/mode_setter.cpp`).
 *
 * @param timing Any timing.
 * @param pixels_per_clock The pixels the pixel valve takes a clock: `2` on
 *        the Pi 4, and `1` or `2`, as the firmware set it, on the Pi 5.
 *        `0` gives `false`.
 * @return `true` if every horizontal size is a whole multiple of them,
 *         `false` otherwise.
 */
[[nodiscard]] constexpr bool FitsPixelsPerClock(const Timing &timing, unsigned pixels_per_clock) {
  return pixels_per_clock != 0 && timing.h_active % pixels_per_clock == 0 && timing.h_front % pixels_per_clock == 0 &&
         timing.h_sync % pixels_per_clock == 0 && timing.h_back % pixels_per_clock == 0;
}

}  // namespace kms

#endif  // PRVSLY_CORE_HDMI_TIMING_HPP_
