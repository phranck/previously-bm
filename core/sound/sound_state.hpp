/**
 * @file sound_state.hpp
 * @brief Which of the Pi's sound outputs plays, and its name.
 *
 * The kernel keeps one state: the output playing and its name, or none
 * while nothing plays. `Pi4Sound` (`boards/raspberry-pi/sound/sound_output.hpp`)
 * makes it for each output it starts, the log names the output by it, and
 * the admin's status tells it (`interface/admin-board/pi_readings.hpp`).
 * Neither works the output out for itself. Pure, so `sound_state_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SOUND_SOUND_STATE_HPP_
#define PRVSLY_CORE_SOUND_SOUND_STATE_HPP_

#include "core/sound/sound_port.hpp"
#include "core/text/text_line.hpp"

#include <optional>
#include <string_view>

namespace prvsly {

/// The name of a USB sound device whose product string is empty: `"USB"`,
/// as in `"USB sound, 48000 Hz"`.
inline constexpr std::string_view kUnnamedUsbSound = "USB";

/// The name of HDMI before its port's number: `"HDMI"`, as in `"HDMI0"` and
/// `"HDMI1"`.
inline constexpr std::string_view kHdmiSoundName = "HDMI";

/// The name of the headphone jack: `"Headphone jack"`.
inline constexpr std::string_view kHeadphoneJackSoundName = "Headphone jack";

/** @brief Which sound output plays, and its name. */
struct SoundState {
  /// The output playing; none, the default, while nothing plays.
  std::optional<SoundPort> port{};
  /// Its name: a USB sound device's product name, `kUnnamedUsbSound` where
  /// it has none, `"HDMI0"` or `"HDMI1"`, or `kHeadphoneJackSoundName`;
  /// empty, the default, while nothing plays.
  TextLine name{};
};

/**
 * @brief The state of a USB sound device that plays.
 * @param product The device's product string, any; the first
 *        `TextLine::kLengthMax` characters are kept.
 * @return `SoundPort::Usb`, named @p product, or `kUnnamedUsbSound` where
 *         @p product is empty.
 */
[[nodiscard]] SoundState UsbSoundState(std::string_view product);

/**
 * @brief The state of HDMI that plays.
 * @param hdmi The port the sound goes to: `0` for HDMI0, `1` for HDMI1.
 * @return `SoundPort::Hdmi`, named `kHdmiSoundName` and @p hdmi: `"HDMI0"`
 *         or `"HDMI1"`.
 */
[[nodiscard]] SoundState HdmiSoundState(unsigned hdmi);

/**
 * @brief The state of the headphone jack that plays.
 * @return `SoundPort::HeadphoneJack`, named `kHeadphoneJackSoundName`.
 */
[[nodiscard]] SoundState HeadphoneJackSoundState();

}  // namespace prvsly

#endif  // PRVSLY_CORE_SOUND_SOUND_STATE_HPP_
