/**
 * @file video_modes.hpp
 * @brief The video modes the kernel switches between, and choosing one
 *        for the resolution setting and a frame rate.
 *
 * The kernel switches between the CTA-861 modes it knows (720p and 1080p
 * at 60 and 50 Hz) and the display's own preferred mode from its EDID, each
 * at its own pixel clock. Of a size, the CTA mode whose refresh is nearest
 * the frame rate the emulator asks for is the one chosen. 1024x768, which
 * no CTA mode has, is taken from the display's own detailed timings.
 *
 * Source: CTA-861 (the timings of VIC `4`, `16`, `19` and `31`, the pixel
 * clock tolerance of +/-0.5 %).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_HDMI_VIDEO_MODES_HPP_
#define PRVSLY_CORE_HDMI_VIDEO_MODES_HPP_

#include "core/hdmi/edid.hpp"
#include "core/hdmi/timing.hpp"
#include "core/settings/settings.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace kms {

/**
 * @brief What the video mode is to run at.
 *
 * The Pi's kernel fills one in each time the emulator asks for its frame
 * rate (`HostAv::MatchRate` in `boards/raspberry-pi/kernel/host_av_pi4.cpp`),
 * and the display core switches to the mode it asks for
 * (`DisplayCore::MatchRate` in `boards/raspberry-pi/display/display_core.hpp`).
 */
struct ModeRequest {
  /// The frames a second the emulator asks for, from `0.0`; `0.0` by
  /// default. Previous asks for `60.0` (`PRVSLY_NEXT_DISPLAY_HZ` in
  /// `emulator/previous/machine/next_machine.h`). `ChooseMode()` takes the
  /// known mode whose refresh is nearest it.
  double fps = 0.0;
  /// The HDMI sound's samples a second, from `0`; `0` by default. The kernel
  /// passes `48000`. The mode setter works out the sound's CTS for the mode
  /// from it (`HdmiModeSetter::SetAudioClock`), and `0` leaves the CTS as
  /// it is.
  unsigned audio_sample_rate = 0;
  /// The lines asked for: `1080`, `720` or `768` for that size if the
  /// display lists it, or `PRVSLY_RESOLUTION_AUTO_LINES`, `0` and the default, for
  /// the display's preferred mode. Any other number asks for no mode. The
  /// kernel takes it from the resolution setting
  /// (`prvsly_resolution_lines()` in `core/settings/settings.h`).
  /// `RequestedMode()` chooses by it, and the display core's log says by it
  /// which mode was missing (`DisplayCore::LogNotRequested`).
  unsigned lines = PRVSLY_RESOLUTION_AUTO_LINES;
};

/**
 * @brief The CTA-861 timing for a video identification code.
 * @param vic Any code; `4`, `16`, `19` and `31` are the ones the kernel
 *        knows.
 * @return Its timing, or `nullptr` for any other code.
 */
const Timing *CtaMode(unsigned vic);

/**
 * @brief The size the resolution setting asks for with a number of lines.
 *
 * The known modes' sizes first, then 1024x768, which no known mode has and
 * which `RequestedMode()` takes from the display's detailed timings.
 * `RequestedMode()` finds the size the resolution setting asks for by it,
 * and the display core's log names that size when the display lists no mode
 * of it (`DisplayCore::LogNotRequested`).
 *
 * @param lines Any number of lines; `720`, `768` and `1080` have a size.
 * @return 1280x720 for `720`, 1024x768 for `768`, 1920x1080 for `1080`, and
 *         `std::nullopt` for any other number.
 */
std::optional<Size> SizeWithLines(unsigned lines);

/**
 * @brief The display's own mode of a size nearest a frame rate.
 *
 * Of the EDID's detailed timings of @p size, the one whose refresh is
 * nearest @p fps, at its own pixel clock; of two as near, the first the
 * EDID lists. `RequestedMode()` takes a size no known mode has by it.
 *
 * @param size The size wanted, any.
 * @param fps The frames a second asked for, any.
 * @param edid What the display takes; one that isn't valid has no detailed
 *        timings.
 * @return The timing, or `std::nullopt` if the display lists none of that
 *         size.
 */
std::optional<Timing> DetailedMode(const Size &size, double fps, const Edid &edid);

/**
 * @brief A mode's active sizes and totals, as read back from a pixel valve.
 *
 * It has no default of its own; `ModeTotals{}` is all `0`.
 */
struct ModeTotals {
  unsigned h_active;             ///< Active pixels a line, from `0`.
  unsigned h_total;              ///< Pixels a line, blanking included, from `0`.
  unsigned v_active;             ///< Active lines, from `0`.
  unsigned v_total;              ///< Lines, blanking included, from `0`.
};

/**
 * @brief The known mode with a mode's sizes and totals.
 *
 * The mode setter learns the mode the firmware set by it, from the pixel
 * valve's timings (`HdmiModeSetter::Current` in
 * `boards/raspberry-pi/display/mode_setter.cpp`). Without a known mode it
 * logs that the mode isn't one the kernel knows and changes no mode.
 *
 * @param totals What the pixel valve runs; any sizes.
 * @return The known mode with all four, or `nullptr` if there is none.
 */
const Timing *FindMode(const ModeTotals &totals);

/**
 * @brief The CTA-861 code of a timing, if it is a mode the kernel knows.
 *
 * `ReadTiming` in `edid.cpp` gives every detailed timing of an EDID its
 * code by it.
 *
 * @param timing Any timing, a display's detailed timing say.
 * @return The VIC, `4`, `16`, `19` or `31`, of the known mode with the same
 *         shape and a pixel clock within CTA-861's 0.5 % of its own; `0` for
 *         any other timing.
 */
std::uint8_t CtaVic(const Timing &timing);

/**
 * @brief The mode nearest a frame rate, at a mode's size.
 *
 * Of the known modes of @p current's size, the one whose refresh is
 * nearest @p fps, at its own pixel clock; of two as near, the 60 Hz one.
 * `RequestedMode()` chooses through it, and the mode setter when it keeps
 * the size that runs (`HdmiModeSetter::KeepSizeMatchRate`).
 *
 * @param current The mode whose size is kept; only its `h_active` and
 *        `v_active` count.
 * @param fps The frames a second asked for, any.
 * @param edid What the display takes.
 * @return The mode, or `std::nullopt` if no known mode has that size, the
 *         EDID isn't valid, or the display doesn't list the nearest.
 */
std::optional<Timing> ChooseMode(const Timing &current, double fps, const Edid &edid);

/**
 * @brief The mode the resolution setting asks for.
 *
 * `1080` or `720` lines is the CTA mode of that size nearest the request's
 * frame rate, as `ChooseMode()` chooses it. `768` lines is the display's own
 * 1024x768 mode nearest it, as `DetailedMode()` finds it among the EDID's
 * detailed timings, since no CTA mode has that size.
 * `PRVSLY_RESOLUTION_AUTO_LINES` is the display's preferred mode: if it is a
 * CTA mode, the one of its size nearest the frame rate where the display
 * lists that, and otherwise the preferred mode as it is. The display core
 * switches to it
 * (`DisplayCore::MatchRate` in `boards/raspberry-pi/display/display_core.hpp`).
 *
 * @param request The lines and the frame rate asked for.
 * @param edid What the display takes.
 * @return The mode; `std::nullopt` if the display lists no mode of that
 *         size or names no preferred mode, or the lines are another number.
 */
std::optional<Timing> RequestedMode(const ModeRequest &request, const Edid &edid);

/**
 * @brief The mode a port the kernel starts itself runs first.
 *
 * The Pi 5's firmware starts no port without a display at boot, so a display
 * plugged in later gets its mode from the kernel (`DisplayCore::Attach` in
 * `boards/raspberry-pi/display/display_core.hpp`). Of the mode @p request
 * asks for (`RequestedMode()`), the display's preferred mode at its frame
 * rate, and 1080p60, the first the port can run.
 *
 * @param request The lines and the frame rate asked for.
 * @param edid What the display takes; without a valid one only 1080p60 is
 *        left.
 * @param can_run Whether the port runs a mode: `true` if it does.
 * @return The mode; `std::nullopt` if the port runs none of them.
 */
std::optional<Timing> StartingMode(const ModeRequest &request, const Edid &edid,
                                   const std::function<bool(const Timing &)> &can_run);

/// What a port the kernel starts runs before the emulator asked for a frame
/// rate: the display's preferred mode (`PRVSLY_RESOLUTION_AUTO_LINES`) at
/// `60.0` frames a second, the rate Previous asks for
/// (`PRVSLY_NEXT_DISPLAY_HZ` in `emulator/previous/machine/next_machine.h`),
/// and no sound clock (`0`). `DisplayCore::Attach` and `Pi4Video` take it.
inline constexpr ModeRequest kStartingRequest{.fps = 60.0, .audio_sample_rate = 0,
                                              .lines = PRVSLY_RESOLUTION_AUTO_LINES};

}  // namespace kms

#endif  // PRVSLY_CORE_HDMI_VIDEO_MODES_HPP_
