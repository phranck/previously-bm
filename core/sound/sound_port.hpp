/**
 * @file sound_port.hpp
 * @brief The Pi's sound outputs: a USB sound device, HDMI and the headphone
 *        jack.
 *
 * The order the `audio_out` setting tries them in
 * (`boards/raspberry-pi/sound/sound_order.hpp`) and the state of the output
 * that plays (`core/sound/sound_state.hpp`) name them by this. It lives in
 * `core`, below every other layer, so the admin, which may not build on the
 * boards, names the output playing by the same values.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SOUND_SOUND_PORT_HPP_
#define PRVSLY_CORE_SOUND_SOUND_PORT_HPP_

#include <cstddef>

namespace prvsly {

/** @brief One of the Pi's sound outputs. */
enum class SoundPort {
  /// The first USB sound device with an output, through Circle's USB audio
  /// driver.
  Usb,
  /// HDMI, on the port with a display on it, HDMI0 if both or neither have
  /// one.
  Hdmi,
  /// The headphone jack of a Pi 4 B, through Circle's PWM driver.
  HeadphoneJack,
};

/// How many outputs there are: `3`, one for each `SoundPort`.
inline constexpr std::size_t kSoundPortCount = 3;

}  // namespace prvsly

#endif  // PRVSLY_CORE_SOUND_SOUND_PORT_HPP_
