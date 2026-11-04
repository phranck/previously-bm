/**
 * @file firmware.hpp
 * @brief What the direct display drivers ask the VideoCore firmware.
 *
 * Through its mailbox property interface: a display's EDID, and the rates
 * of the clocks HDMI runs on.
 *
 * Sources:
 *  - Raspberry Pi firmware wiki, "Mailbox property interface"
 *    (https://github.com/raspberrypi/firmware/wiki/Mailbox-property-interface):
 *    "get EDID block" (`0x00030020`) for the default display, "get clock
 *    rate" and "set clock rate".
 *  - Raspberry Pi Linux, `include/soc/bcm2835/raspberrypi-firmware.h`:
 *    `RPI_FIRMWARE_GET_EDID_BLOCK_DISPLAY`, `0x00030023`, the same with a
 *    display ID after the block number.
 *  - Circle, `include/circle/bcmpropertytags.h`: the tags' layouts.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_FIRMWARE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_FIRMWARE_HPP_

#include "core/hdmi/edid.hpp"

#include <cstddef>
#include <cstdint>

namespace kms {

/** @brief The EDID read from a display, and what it says. */
struct DisplayEdid {
  EdidBytes bytes{};             ///< The blocks read, base block first; all `0` by default.
  std::size_t blocks = 0;        ///< How many were read, `0` to `4`; `0` by default.
  /// What they say; not valid without blocks. The mode setter chooses modes
  /// from it, and HDMI or DVI by it.
  Edid edid;
};

/** @brief Which display, and where to ask for its EDID. */
struct EdidSource {
  unsigned port;                 ///< HDMI0 (`0`) or HDMI1 (`1`), for the log.
  /// The firmware's display ID, from the port table
  /// (`PortWiring::display_id`).
  std::uint32_t display_id;
  /// `true` to ask with the older tag as well, for the default display, if
  /// the newer one gives nothing usable; the mode setter asks so for HDMI0
  /// only.
  bool default_display_too;
};

/**
 * @brief Reads a display's EDID, and logs what it holds, each detailed
 *        timing on a line of its own.
 *
 * The log hears `"EDID (HDMI"`, the port, the blocks, `"HDMI"`, `"DVI"` or
 * `"not valid"`, the video modes and the detailed timings, then
 * `"EDID timing "` for each, the first marked `", preferred"` if it is.
 *
 * @param source The display, and which of the firmware's tags to ask.
 * @return The base block and as many extensions as it announces and the
 *         firmware gives, up to three.
 */
DisplayEdid ReadDisplayEdid(const EdidSource &source);

/**
 * @brief A clock's rate.
 * @param clock_id The firmware's ID of the clock: `hdmi::ClockHsm`, `13`, or
 *        `hdmi::ClockBvb`, `14`.
 * @return Its rate in Hz, `0` if the firmware doesn't say.
 */
std::uint32_t ClockRate(std::uint32_t clock_id);

/** @brief A clock and the rate it is to run at. */
struct ClockSetting {
  std::uint32_t clock_id;        ///< The firmware's ID of the clock; no default.
  std::uint32_t hz;              ///< The rate, in Hz; no default.
};

/**
 * @brief Sets a clock's rate, without the firmware's turbo setting.
 * @param setting The clock and its rate.
 * @return `false` if the firmware refuses; `true` otherwise.
 *         `RaiseHdmiClocks()` leaves the answer aside.
 */
bool SetClockRate(const ClockSetting &setting);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_FIRMWARE_HPP_
