/**
 * @file test_tone.hpp
 * @brief The Control Board's test tone, made a piece at a time.
 *
 * The tone is two seconds of 440 Hz, the A above middle C. It is made as the
 * output has room for it, a piece at a time, and never waits for that room,
 * so the menu's loop goes on between the pieces: the pointer follows the
 * mouse and the picture is shown while the tone plays
 * (`prvsly_next_sound_test_tone_step` in `sound_calls.cpp`, which the menu
 * calls on each of its rounds).
 *
 * Knows nothing of Previous or the machine, so `sound_test.cpp` tests it on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SOUND_TEST_TONE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_SOUND_TEST_TONE_HPP_

#include <cstdint>
#include <span>

namespace prvsly {

/// The test tone's pitch: `440.0` Hz, the A above middle C.
inline constexpr double kToneHz = 440.0;
/// Its loudness: `12000.0` of `32767`, before the volume.
inline constexpr double kToneAmplitude = 12000.0;
/// Its length: `2` seconds, at the rate it is made at.
inline constexpr unsigned kToneSeconds = 2;

/** @brief The test tone: what is left of it, and where its sine stands. */
class TestTone {
public:
  /**
   * @brief Starts the tone again from its beginning.
   * @param rate The rate it is made at, in Hz: the NeXT's 44.1 kHz or the
   *        output's; `0` starts nothing.
   */
  void Start(unsigned rate);

  /**
   * @brief Whether some of the tone is left to play.
   * @return `true` from `Start()` with a rate until `Fill()` has made all of
   *         it; `false` at the start.
   */
  [[nodiscard]] bool Playing() const { return m_nLeft > 0; }

  /**
   * @brief The frames left to play.
   * @return From `kToneSeconds` times the rate after `Start()` down to `0`;
   *         `0` at the start.
   */
  [[nodiscard]] unsigned Left() const { return m_nLeft; }

  /**
   * @brief Makes the next frames of the tone, going on from where the last
   *        call ended.
   * @param samples Where they go, interleaved stereo; both channels get the
   *        tone, from `-12000` to `12000` (`kToneAmplitude`). As many frames
   *        as it holds are made, or what is left, if that is less; the rest
   *        is left as it was.
   * @return The frames made; `0` once the tone has played.
   */
  unsigned Fill(std::span<std::int16_t> samples);

private:
  unsigned m_nLeft = 0;    ///< The frames left to play; `0`, none, at the start.
  double m_fPhase = 0.0;   ///< The sine's phase, from `0` up to a full turn; `0` at the start and after `Start()`.
  double m_fStep = 0.0;    ///< The phase from one frame to the next, a full turn times `kToneHz` over the rate; `0` at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_SOUND_TEST_TONE_HPP_
