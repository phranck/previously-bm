/**
 * @file sound_output.h
 * @brief The emulator's sound output.
 *
 * All of it runs on core 1 and never waits: the emulator asks how much
 * fits and writes no more (`emulator/previous/sound/sound_calls.cpp`). The
 * Pi plays the sound on a USB sound device, HDMI or its headphone jack, as
 * the `audio_out` setting chooses, and writes it to the driver from a worker
 * core (`Pi4Sound` in `boards/raspberry-pi/sound/sound_output.hpp`). The desktop simulator
 * keeps a queue that plays on its simulated clock and that nobody hears
 * (`SoundPace` in `boards/desktop/sound/sound_pace.hpp`).
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_SOUND_OUTPUT_H_
#define PRVSLY_HOST_SOUND_OUTPUT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The rate a latency asked of the output is counted at, in Hz: 44100,
 *        the NeXT's own. `prvsly_sound_open()` takes its `latency_frames` at
 *        this rate whatever rate the output plays at.
 */
#define PRVSLY_SOUND_LATENCY_RATE 44100U

/**
 * @brief Opens the sound output.
 *
 * The emulator opens it as it starts and again after the menu changes the
 * resolution (`prvsly_next_sound_open` in
 * `emulator/previous/sound/sound_calls.cpp`), and paces the NeXT's sound to
 * keep queued what `prvsly_sound_latency_frames()` says the output keeps.
 *
 * @param freq The rate the emulator's samples have, which both boards
 *        leave aside: each plays at its own rate and returns it. The
 *        emulator passes the NeXT's `44100` (`prvsly::kNextSoundRate`).
 * @param channels `2` for stereo, whose samples come left first; on the Pi
 *        any other value is mono, and in the desktop simulator any value of
 *        `1` or less. A mono sample goes to both sides. The emulator passes
 *        `2` (`prvsly::kSoundChannels`).
 * @param latency_frames How much to keep queued, in frames at
 *        `PRVSLY_SOUND_LATENCY_RATE`, any. The emulator passes the
 *        `audio_buffer_ms` setting, 20 to 500 ms, as `882` to `22050` frames.
 *        The output keeps it as far as it can, and
 *        `prvsly_sound_latency_frames()` says what it keeps.
 * @return The rate the output plays at, to which the emulator converts the
 *         NeXT's sound: `48000` on the Pi, and in the desktop simulator
 *         `PRVSLY_SIM_RATE` from `8000` up, else `44100`. `0` on the Pi
 *         without sound, as when no output started and `audio_out` is
 *         `hdmi` or `headphones`, and the emulator then logs `"sound: no
 *         output"` and plays nothing. With `auto` and `usb` the Pi returns
 *         its rate, as a USB sound device plugged in later plays.
 */
unsigned prvsly_sound_open(unsigned freq, int channels, unsigned latency_frames);

/**
 * @brief The latency the output keeps since `prvsly_sound_open()`, which
 *        `prvsly_sound_free_frames()` fills to.
 *
 * It is the latency asked for, at the output's rate, unless the output cannot
 * keep that: the Pi 4 and 5 keep at least two of their DMA transfers and at
 * most what their queue holds (`boards/raspberry-pi/sound/sound_latency.hpp`).
 * The emulator paces its sound by this one, because a fill read against any
 * other is wrong by the difference.
 *
 * @return Frames, at the rate `prvsly_sound_open()` returned; 0 while no
 *         output is open.
 */
unsigned prvsly_sound_latency_frames(void);

/**
 * @brief How much may be written without going past the latency.
 *
 * The emulator writes no more than this. A piece of the NeXT's sound
 * larger than it loses the rest, which the log hears of once
 * (`"sound: no room, "`), and while the output is over half full the NeXT's
 * sound waits (`Audio_Output_Queue_Size` in
 * `emulator/previous/sound/sound_calls.cpp`).
 *
 * @return Frames at the output's rate: the latency the output keeps
 *         (`prvsly_sound_latency_frames()`) less the frames it holds; `0`
 *         once it holds that much, and while no output is open. On the Pi,
 *         while it is open and nothing plays, half the latency, where the
 *         emulator's pacing runs as it does with an output, and what is
 *         written is dropped.
 */
unsigned prvsly_sound_free_frames(void);

/**
 * @brief Queues samples.
 *
 * The emulator has turned them down to the `volume` setting already
 * (`prvsly::ScaleVolume`); the Pi plays them at full volume (`kFullVolume`
 * in `boards/raspberry-pi/kernel/host_av_pi4.cpp`). It queues them as stereo
 * for a job on a worker core, which writes them to the driver in pieces of
 * 512 frames, and core 0's watch hears `WritingSound` while they are queued. In the
 * live mode the desktop simulator also mixes them to mono for its live
 * page.
 *
 * @param samples The samples, signed 16-bit, @p frames times the channels
 *        of them, left first if stereo. The Pi writes nothing for `NULL`.
 * @param frames How many frames, at most what `prvsly_sound_free_frames()`
 *        gave; the Pi writes nothing without sound.
 */
void prvsly_sound_write(const int16_t *samples, unsigned frames);

/** @brief Which output plays, as `prvsly_sound_playing()` tells it. */
enum prvsly_sound_plays {
	PRVSLY_PLAYS_NOTHING,         /**< No output plays: `0`. */
	PRVSLY_PLAYS_USB,             /**< A USB sound device: `1`. */
	PRVSLY_PLAYS_HDMI,            /**< HDMI0 or HDMI1: `2`. */
	PRVSLY_PLAYS_HEADPHONE_JACK   /**< The headphone jack: `3`. */
};

/**
 * @brief Which output plays now, and its name; on the emulator's thread,
 *        between its frames, as the Control Board's Sound panel reads it while it
 *        is open (`interface/f12/front/menu_front.cpp`).
 *
 * The Pi tells the state its sound keeps, which the admin's status tells
 * too (`Pi4Sound::State()` in `boards/raspberry-pi/sound/sound_output.hpp`).
 * The desktop simulator, whose sound nobody hears, tells nothing.
 *
 * @param name Where the output's name goes, with its NUL, cut to fit: a USB
 *        sound device's product name, `HDMI0` or `HDMI1`, or `Headphone
 *        jack` (`core/sound/sound_state.hpp`); empty while nothing plays.
 *        `NULL` takes nothing.
 * @param size The bytes @p name holds; `0` takes nothing.
 * @return The output playing; `PRVSLY_PLAYS_NOTHING` while none does.
 */
enum prvsly_sound_plays prvsly_sound_playing(char *name, unsigned size);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_SOUND_OUTPUT_H_ */
