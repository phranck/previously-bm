/**
 * @file next_sound.h
 * @brief The NeXT's sound output, its volume and a test tone.
 *
 * The front end opens the output once its display is set up, and keeps it
 * fed with silence while a menu waits; the menu sets the volume and plays
 * the test tone (`sound_calls.cpp`).
 *
 * This header is C, for the emulator's C as much as its C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SOUND_NEXT_SOUND_H_
#define PRVSLY_EMULATOR_PREVIOUS_SOUND_NEXT_SOUND_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Opens the sound output, keeping as much queued as the
 *        `audio_buffer_ms` setting asks.
 *
 * The setting is read each time, from `20` to `500` ms, `120` without it
 * (`core/settings/settings.h`), and asked of the output in frames at
 * `PRVSLY_SOUND_LATENCY_RATE`. The NeXT's sound is then paced by the
 * latency the output keeps (`prvsly_sound_latency_frames()`). The front end
 * opens it as the emulator starts and after each display mode change
 * (`prvsly_next_main` and `prvsly_next_display_mode_changed` in
 * `emulator/previous/machine/front_end.cpp`).
 *
 * @return The output's sample rate, `48000` on the Pi; or `0` for no
 *         sound, which the log hears as `"sound: no output"`, and then
 *         nothing is played.
 */
unsigned prvsly_next_sound_open(void);

/**
 * @brief Keeps the output half full with silence, while the NeXT sends
 *        nothing.
 *
 * The front end calls it on each of its rounds while the NeXT is stopped,
 * in the menu or a message (`prvsly_next_idle` in
 * `emulator/previous/machine/front_end.cpp`). It writes nothing while the
 * output is half full or more, or without an output.
 */
void prvsly_next_sound_feed_silence(void);

/**
 * @brief Starts two seconds of a 440 Hz tone (the A above middle C), to
 *        check the sound's pitch, and queues what the output has room for
 *        now.
 *
 * The Control Board's Sound panel's Play NeXT Tone and Play Test Tone call it
 * (`interface/f12/front/menu_front.cpp`), and the log hears
 * `"sound: test tone, 440 Hz at "` and the rate. It returns at once; the
 * rest plays as `prvsly_next_sound_test_tone_step()` is called. A tone
 * started again begins again. Without an output it does nothing.
 *
 * @param next_way `0` to write it at the output's rate, at the volume;
 *        any other value to make it at the NeXT's 44.1 kHz and send it the
 *        way the NeXT's sound goes, paced and converted to the output's
 *        rate.
 */
void prvsly_next_sound_test_tone(int next_way);

/**
 * @brief Plays on the test tone: queues as much of what is left as the
 *        output has room for now, and returns without waiting for more.
 *
 * The Control Board calls it on each of its rounds, before
 * `prvsly_next_idle()`, which would put silence between the tone's pieces
 * otherwise; so the menu's pointer and picture go on while the tone plays.
 * What is left of a tone when the menu closes is not played.
 *
 * @return `1` while some of the tone is left; `0` once it has all been
 *         queued, and without a tone started.
 */
int prvsly_next_sound_test_tone_step(void);

/**
 * @brief The volume.
 *
 * The `volume` setting, read once, at the first call; `100` without it,
 * and a number outside `0` to `PRVSLY_SETTING_VOLUME_MAX` counts as the
 * nearer end. Every write to the output is turned down to it, and the F12
 * menu's Sound panel shows it and offers it in steps of `10`
 * (`interface/f12/menu_settings.hpp`).
 *
 * @return `0` (silent) to `PRVSLY_SETTING_VOLUME_MAX`, `100` (full).
 */
int prvsly_next_volume(void);

/**
 * @brief Sets the volume and keeps it in `previously.cfg`.
 *
 * The next write to the output is at the new volume. A setting that cannot
 * be set or saved is logged as `"sound: cannot save volume= in
 * previously.cfg"`, and the volume holds until the emulator restarts.
 *
 * @param volume `0` to `PRVSLY_SETTING_VOLUME_MAX`; others are taken as the
 *        nearest. The menu sets `0` to `100` in steps of `10`.
 */
void prvsly_next_set_volume(int volume);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_SOUND_NEXT_SOUND_H_ */
