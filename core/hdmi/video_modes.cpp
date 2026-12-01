/**
 * @file video_modes.cpp
 * @brief The known video modes and choosing one: see `video_modes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/hdmi/video_modes.hpp"

#include "core/settings/settings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ranges>

namespace kms {

namespace {

/// 720p's pixel clock: 74.25 MHz, for VIC `4` and `19`.
constexpr std::uint32_t k720pClockHz = 74250000;
/// 1080p's pixel clock: 148.5 MHz, for VIC `16` and `31`.
constexpr std::uint32_t k1080pClockHz = 148500000;

/// The CTA-861 modes the kernel switches between: VIC `4`, 720p at 60 Hz;
/// VIC `19`, 720p at 50 Hz; VIC `16`, 1080p at 60 Hz; and VIC `31`, 1080p
/// at 50 Hz; all with both syncs active high. `CtaMode()`,
/// `SizeWithLines()`, `FindMode()`, `CtaVic()` and `ChooseMode()` look
/// through them in this order, so of two modes as near the frame rate,
/// `ChooseMode()` takes the 60 Hz one.
constexpr std::array<Timing, 4> kModes = {{
    {.vic = 4, .pixel_hz = k720pClockHz,
     .h_active = 1280, .h_front = 110, .h_sync = 40, .h_back = 220,
     .v_active = 720, .v_front = 5, .v_sync = 5, .v_back = 20,
     .h_positive = true, .v_positive = true},
    {.vic = 19, .pixel_hz = k720pClockHz,
     .h_active = 1280, .h_front = 440, .h_sync = 40, .h_back = 220,
     .v_active = 720, .v_front = 5, .v_sync = 5, .v_back = 20,
     .h_positive = true, .v_positive = true},
    {.vic = 16, .pixel_hz = k1080pClockHz,
     .h_active = 1920, .h_front = 88, .h_sync = 44, .h_back = 148,
     .v_active = 1080, .v_front = 4, .v_sync = 5, .v_back = 36,
     .h_positive = true, .v_positive = true},
    {.vic = 31, .pixel_hz = k1080pClockHz,
     .h_active = 1920, .h_front = 528, .h_sync = 44, .h_back = 148,
     .v_active = 1080, .v_front = 4, .v_sync = 5, .v_back = 36,
     .h_positive = true, .v_positive = true},
}};

/// The mode a port the kernel starts falls back to when the display names
/// none the port runs: VIC `16`, 1080p at 60 Hz (`StartingMode()`).
constexpr unsigned kStartingVic = 16;

/// The width of 1024x768, the 4:3 size VESA calls XGA: `1024` pixels a line.
constexpr unsigned kXgaWidth = 1024;

/// The sizes the resolution setting asks for that no known mode has, so
/// `RequestedMode()` takes them from the display's detailed timings: 1024x768
/// for `PRVSLY_RESOLUTION_768_LINES`, which VESA DMT has at 60 Hz and 65 MHz
/// and CTA-861 not at all. `SizeWithLines()` looks through them after the
/// known modes.
constexpr std::array<Size, 1> kDetailedOnlySizes = {{
    {.width = kXgaWidth, .height = PRVSLY_RESOLUTION_768_LINES},
}};

/**
 * @brief The size in `kDetailedOnlySizes` with a number of lines.
 * @param lines Any number of lines; `768` has one.
 * @return 1024x768 for `768`, and `std::nullopt` for any other number.
 */
std::optional<Size> DetailedOnlySize(unsigned lines) {
  const auto *size = std::ranges::find(kDetailedOnlySizes, lines, &Size::height);
  if (size == kDetailedOnlySizes.end()) {
    return std::nullopt;
  }
  return *size;
}

/// CTA-861's pixel clock tolerance: `0.005`, +/-0.5 %. `CtaVic()` gives a
/// timing a known mode's VIC only if its clock lies within it, so a wider
/// tolerance takes more of a display's detailed timings as known modes.
constexpr double kClockTolerance = 0.005;

/**
 * @brief The first known mode that matches.
 * @param matches Says whether a mode is the one looked for: `true` for it,
 *        `false` for any other.
 * @return The mode, or `nullptr` if none matches.
 */
template <typename Matches>
const Timing *FindKnown(Matches matches) {
  const auto *mode = std::ranges::find_if(kModes, matches);
  return mode != kModes.end() ? mode : nullptr;
}

/**
 * @brief Whether a pixel clock is a mode's, as CTA-861 allows.
 * @param clock_hz The clock in hertz, any.
 * @param nominal_hz The mode's own clock in hertz, a known mode's.
 * @return `true` within `kClockTolerance` of it, `false` otherwise.
 */
bool WithinClockTolerance(double clock_hz, double nominal_hz) {
  return std::fabs(clock_hz / nominal_hz - 1.0) <= kClockTolerance;
}

}  // namespace

const Timing *CtaMode(unsigned vic) {
  return FindKnown([vic](const Timing &timing) { return timing.vic == vic; });
}

std::optional<Size> SizeWithLines(unsigned lines) {
  if (const Timing *mode = FindKnown([lines](const Timing &timing) { return timing.v_active == lines; })) {
    return Size{.width = mode->h_active, .height = mode->v_active};
  }
  return DetailedOnlySize(lines);
}

std::optional<Timing> DetailedMode(const Size &size, double fps, const Edid &edid) {
  auto same_size = edid.DetailedModes() | std::views::filter([&size](const Timing &timing) {
                     return timing.h_active == size.width && timing.v_active == size.height;
                   });
  const auto nearest = std::ranges::min_element(
      same_size, {}, [fps](const Timing &timing) { return std::fabs(timing.Refresh() - fps); });
  if (nearest == same_size.end()) {
    return std::nullopt;
  }
  return *nearest;
}

const Timing *FindMode(const ModeTotals &totals) {
  return FindKnown([&totals](const Timing &timing) {
    return timing.h_active == totals.h_active && timing.HTotal() == totals.h_total &&
           timing.v_active == totals.v_active && timing.VTotal() == totals.v_total;
  });
}

std::uint8_t CtaVic(const Timing &timing) {
  const Timing *known = FindMode(
      {.h_active = timing.h_active, .h_total = timing.HTotal(), .v_active = timing.v_active, .v_total = timing.VTotal()});
  if (known == nullptr || !SameShape(timing, *known) || !WithinClockTolerance(timing.pixel_hz, known->pixel_hz)) {
    return 0;
  }
  return known->vic;
}

std::optional<Timing> ChooseMode(const Timing &current, double fps, const Edid &edid) {
  auto same_size = kModes | std::views::filter([&current](const Timing &timing) {
                     return timing.h_active == current.h_active && timing.v_active == current.v_active;
                   });
  const auto nearest = std::ranges::min_element(
      same_size, {}, [fps](const Timing &timing) { return std::fabs(timing.Refresh() - fps); });
  if (nearest == same_size.end() || !edid.valid || !edid.Supports(nearest->vic)) {
    return std::nullopt;
  }
  return *nearest;
}

std::optional<Timing> RequestedMode(const ModeRequest &request, const Edid &edid) {
  if (request.lines == PRVSLY_RESOLUTION_AUTO_LINES) {
    const std::optional<Timing> preferred = edid.PreferredMode();
    // A mode that isn't a CTA one is the display's own: it runs as named.
    if (!preferred || preferred->vic == 0) {
      return preferred;
    }
    return ChooseMode(*preferred, request.fps, edid).value_or(*preferred);
  }
  // A size no known mode has runs only as one of the display's own timings.
  if (const std::optional<Size> own = DetailedOnlySize(request.lines)) {
    return DetailedMode(*own, request.fps, edid);
  }
  const std::optional<Size> size = SizeWithLines(request.lines);
  if (!size) {
    return std::nullopt;
  }
  // `ChooseMode()` takes only the size from the mode it is given.
  Timing sized;
  sized.h_active = size->width;
  sized.v_active = size->height;
  return ChooseMode(sized, request.fps, edid);
}

std::optional<Timing> StartingMode(const ModeRequest &request, const Edid &edid,
                                   const std::function<bool(const Timing &)> &can_run) {
  ModeRequest preferred = request;
  preferred.lines = PRVSLY_RESOLUTION_AUTO_LINES;
  const std::array<std::optional<Timing>, 3> candidates = {
      RequestedMode(request, edid),
      RequestedMode(preferred, edid),
      *CtaMode(kStartingVic),
  };
  for (const std::optional<Timing> &candidate : candidates) {
    if (candidate && can_run(*candidate)) {
      return candidate;
    }
  }
  return std::nullopt;
}

}  // namespace kms
