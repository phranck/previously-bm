/**
 * @file profile.h
 * @brief Where the emulator's thread spends its time besides the NeXT's
 *        CPU, added up for the log.
 *
 * The parts that take time add what they took; the log's report takes the
 * sums every 10 s and starts them again from `0` (`ReportSpeed` in
 * `emulator/previous/machine/front_end.cpp`), and logs each as a share of
 * those seconds, as `"frames 12%"`. Only the emulator's thread calls these,
 * so the sums are plain numbers.
 *
 * This header is C, for the emulator's C as much as its C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_PROFILE_PROFILE_H_
#define PRVSLY_EMULATOR_PREVIOUS_PROFILE_PROFILE_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief What the emulator's thread spends time on besides the NeXT's CPU.
 *
 * The report logs the kinds in this order, from `PRVSLY_PROFILE_FRAMES` up
 * to the last before `PRVSLY_PROFILE_KINDS`.
 */
enum prvsly_profile_kind {
	/** Showing the NeXT's picture: `0`, `"frames"`. The front end adds the
	    time each frame it shows takes (`Tick` in
	    `emulator/previous/machine/front_end.cpp`). */
	PRVSLY_PROFILE_FRAMES,
	/** The NeXT's network: `1`, `"network"`. The front end adds the time
	    each poll of the network takes, 200 times a second of the NeXT's
	    time (`Tick`). */
	PRVSLY_PROFILE_NETWORK,
	/** Writing sound to the output: `2`, `"sound"`. The sound adds the time
	    each write takes, the volume applied (`Write` in
	    `emulator/previous/sound/sound_calls.cpp`). */
	PRVSLY_PROFILE_SOUND,
	/** Pushing written files out to the card: `3`, `"files"`. The front end
	    adds the time it takes once a second while the NeXT runs (`Tick`);
	    the pushes while it is stopped are not counted. */
	PRVSLY_PROFILE_FILES,
	/** Sleeping to keep the NeXT to real time: `4`, `"sleeping"`. The sleep
	    Previous's timing asks for adds the time it slept (`host_sleep_us`
	    in `emulator/previous/host/host_calls.cpp`). */
	PRVSLY_PROFILE_SLEEP,
	/** How many kinds there are: `5`. No kind of its own: it and anything
	    above it, or below `0`, is out of range. `prvsly_profile_add()`
	    adds nothing for such a kind, `prvsly_profile_take()` gives `0` and
	    `prvsly_profile_name()` gives `""`. */
	PRVSLY_PROFILE_KINDS
};

/**
 * @brief Adds time spent on something.
 * @param kind What it went to, `PRVSLY_PROFILE_FRAMES` to
 *        `PRVSLY_PROFILE_SLEEP`; nothing is added for a kind out of range.
 * @param seconds The time, in seconds, from `0` up.
 */
void prvsly_profile_add(enum prvsly_profile_kind kind, double seconds);

/**
 * @brief The time spent on something since the last call, which starts it
 *        again from `0`.
 * @param kind What it went to, `PRVSLY_PROFILE_FRAMES` to
 *        `PRVSLY_PROFILE_SLEEP`.
 * @return The time, in seconds, from `0` up; `0` for a kind out of range.
 */
double prvsly_profile_take(enum prvsly_profile_kind kind);

/**
 * @brief The word the log names a kind by.
 * @param kind The kind, any.
 * @return `"frames"`, `"network"`, `"sound"`, `"files"` or `"sleeping"`, in
 *         `prvsly_profile_kind`'s order; `""` for a kind out of range.
 */
const char *prvsly_profile_name(enum prvsly_profile_kind kind);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_PROFILE_PROFILE_H_ */
