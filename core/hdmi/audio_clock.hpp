/**
 * @file audio_clock.hpp
 * @brief HDMI's audio clock regeneration: the CTS for a pixel clock.
 *
 * The sink rebuilds the sound's clock from the TMDS clock: 128 times the
 * sample rate is the TMDS rate times N over CTS. The sound sets up N for its
 * sample rate. A mode change moves the TMDS rate, so CTS is worked out
 * again.
 *
 * Source: the HDMI specification, audio clock regeneration.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_HDMI_AUDIO_CLOCK_HPP_
#define PRVSLY_CORE_HDMI_AUDIO_CLOCK_HPP_

#include <cstdint>

namespace kms {

/// How many times the sample rate the sink's audio clock runs: `128`, as
/// HDMI defines it. `AudioN()` and `AudioCts()` both work with it, and
/// `AudioCts()` rounds by half of it (`kCtsRounding` in `audio_clock.cpp`).
/// The sink uses the same factor, so another value gives it a wrong clock.
constexpr std::uint64_t kAudioClockFsMultiple = 128;
/// How many audio clock regeneration packets the sink gets a second: `1000`.
/// `AudioN()` divides `128` times the sample rate by it. A larger value makes
/// N smaller and the packets more frequent, a smaller one the opposite.
constexpr std::uint32_t kAudioNPerSecond = 1000;

/**
 * @brief The audio clock regeneration's N for a sample rate, as Circle sets
 *        it.
 * @param sample_rate The samples a second, from `0`. The HDMI sound passes
 *        `48000` (`Pi4Sound::kSampleRate` in
 *        `boards/raspberry-pi/sound/sound_output.hpp`).
 * @return `128` times @p sample_rate over `1000`, rounded down: `6144` for
 *         `48000`, and `0` for `0`. A rate below `8192000` gives an N that
 *         fits the 20 bits of `CRP_CFG`'s N. The HDMI sound writes it there
 *         when it starts (`Pi4HdmiSound::RunHdmi` in
 *         `boards/raspberry-pi/sound/hdmi_sound_device.cpp`), and the mode
 *         setter reads it back for the CTS of each new mode
 *         (`UpdateAudioClock` in `boards/raspberry-pi/display/hdmi.cpp`).
 */
constexpr std::uint32_t AudioN(std::uint32_t sample_rate) {
  return static_cast<std::uint32_t>(sample_rate * kAudioClockFsMultiple / kAudioNPerSecond);
}

/**
 * @brief What HDMI's audio clock regeneration is worked out from.
 *
 * Each use names all three fields; there is no default.
 */
struct AudioClock {
  /// The TMDS character rate in hertz, from `0`. The mode setter passes the
  /// mode's pixel clock (`Timing::pixel_hz`, in `UpdateAudioClock`), and the
  /// HDMI sound the BVB clock's rate as it starts (`Pi4HdmiSound::RunHdmi`).
  /// `0` gives a CTS of `0`.
  std::uint64_t tmds_hz;
  /// The regeneration's N, from `0` to `1048575`, the 20 bits of
  /// `CRP_CFG`'s N: `AudioN()` of the sample rate, as the sound set it up.
  /// `0` gives a CTS of `0`.
  std::uint32_t acr_n;
  /// The samples a second, from `0`; `48000` in the kernel. `0` makes
  /// `AudioCts()` return `0`.
  std::uint32_t sample_rate;
};

/**
 * @brief The CTS for an audio clock.
 *
 * Both callers write the result into the `CTS_0` and `CTS_1` registers: the
 * HDMI sound as it starts (`Pi4HdmiSound::RunHdmi`), and the mode setter for
 * each mode it sets or keeps (`UpdateAudioClock`), which logs a CTS that
 * changed.
 *
 * @param clock The TMDS rate, N and the sample rate, each as
 *        `AudioClock` describes it.
 * @return The TMDS rate times N over `128` times the sample rate, rounded to
 *         the nearest whole number, from `0` to the largest
 *         `std::uint32_t`. `0` for a sample rate of `0`, if the TMDS rate
 *         times N with the rounding added would overflow 64 bits, or if the
 *         result doesn't fit in 32 bits.
 */
std::uint32_t AudioCts(const AudioClock &clock);

}  // namespace kms

#endif  // PRVSLY_CORE_HDMI_AUDIO_CLOCK_HPP_
