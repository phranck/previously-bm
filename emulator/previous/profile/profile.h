/**
 * @file profile.h
 * @brief Where the emulator's thread spends its time besides the NeXT's
 *        CPU, added up for the log.
 *
 * The parts that take time add what they took; the log's report takes the
 * sums every 10 s and starts them again from `0` (`ReportSpeed` in
 * `emulator/previous/machine/front_end.cpp`), and logs each as a share of
 * those seconds, as `"frames 12%"`. What showing the frames spends its time
 * on is added up part by part as well (`prvsly_frame_part`), and logged after
 * the kinds, as `"(frames: copy 8% overlay 0% capture 0% tasks 2% log 1%
 * picture 1%)"`. Beside the sums the report takes, each kind keeps its
 * total since the start, which nothing resets, so a test reads the exact time
 * between two of the admin's speed readings (`prvsly_profile_total()`). Only
 * the emulator's thread calls these, so the sums are plain numbers.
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
	/** Reading and writing the NeXT's disk images: `4`, `"disk"`. The front
	    end adds the time each of Previous's `File_Read()` and `File_Write()`
	    takes, failed ones included, as the calls around them tell it
	    (`host_file_read_begin()` to `host_file_write_end()` in
	    `emulator/previous/host/prefix.h`). The SCSI disks, the floppy disks
	    and the magneto-optical disks all read and write through them, and
	    so do a printout and a recording of the NeXT's sound. */
	PRVSLY_PROFILE_DISK,
	/** Sleeping to keep the NeXT to real time: `5`, `"sleeping"`. The sleep
	    Previous's timing asks for adds the time it slept (`host_sleep_us`
	    in `emulator/previous/host/host_calls.cpp`). */
	PRVSLY_PROFILE_SLEEP,
	/** How many kinds there are: `6`. No kind of its own: it and anything
	    above it, or below `0`, is out of range. `prvsly_profile_add()`
	    adds nothing for such a kind, `prvsly_profile_take()` gives `0` and
	    `prvsly_profile_name()` gives `""`, and `prvsly_profile_total()`
	    gives `0`. */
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
 * @brief All the time spent on something since the start, which
 *        `prvsly_profile_take()` leaves as it is.
 *
 * Each speed reading carries the totals (`SpeedReading::profile_microseconds`
 * in `emulator/previous/machine/state.hpp`).
 *
 * @param kind What it went to, `PRVSLY_PROFILE_FRAMES` to
 *        `PRVSLY_PROFILE_SLEEP`.
 * @return The time, in seconds, from `0` up; `0` for a kind out of range.
 */
double prvsly_profile_total(enum prvsly_profile_kind kind);

/**
 * @brief The word the log names a kind by.
 * @param kind The kind, any.
 * @return `"frames"`, `"network"`, `"sound"`, `"files"`, `"disk"` or
 *         `"sleeping"`, in `prvsly_profile_kind`'s order; `""` for a kind out
 *         of range.
 */
const char *prvsly_profile_name(enum prvsly_profile_kind kind);

/**
 * @brief What showing one of the NeXT's frames spends its time on: the parts
 *        of `PRVSLY_PROFILE_FRAMES`, which together are all of it.
 *
 * The report logs the parts in this order, from `PRVSLY_FRAME_COPY` up to
 * the last before `PRVSLY_FRAME_PARTS`.
 */
enum prvsly_frame_part {
	/** Copying the NeXT's display to the frame buffer: `0`, `"copy"`. The
	    front end adds the time each frame's copy takes (`ShowFrame` in
	    `emulator/previous/machine/front_end.cpp`): the lines of the NeXT's
	    video memory compared with the last copy's, and those that changed
	    converted (`emulator/previous/screen/screen_copy.hpp`). */
	PRVSLY_FRAME_COPY,
	/** The front end's own drawing over the picture: `1`, `"overlay"`. The
	    front end adds the time the notifications and the boot screen take
	    each frame (`ShowFrame`). */
	PRVSLY_FRAME_OVERLAY,
	/** A picture of the screen copied for the admin or a test build, and a
	    test build's change of its test card: `2`, `"capture"`. The report
	    adds what the board counted (`prvsly_picture_times()` in
	    `host/picture.h`). */
	PRVSLY_FRAME_CAPTURE,
	/** The machine's other tasks, which get their turn once a frame: `3`,
	    `"tasks"`. The report adds what the board counted. */
	PRVSLY_FRAME_TASKS,
	/** Writing the log file: `4`, `"log"`. The report adds what the board
	    counted. */
	PRVSLY_FRAME_LOG,
	/** Putting the frame buffer on the screen: `5`, `"picture"`. The report
	    adds what the board counted. */
	PRVSLY_FRAME_PICTURE,
	/** How many parts there are: `6`. No part of its own: it and anything
	    above it, or below `0`, is out of range.
	    `prvsly_frame_part_add()` adds nothing for such a part,
	    `prvsly_frame_part_take()` gives `0` and `prvsly_frame_part_name()`
	    gives `""`. */
	PRVSLY_FRAME_PARTS
};

/**
 * @brief Adds time a part of showing the frames took.
 * @param part The part, `PRVSLY_FRAME_COPY` to `PRVSLY_FRAME_PICTURE`;
 *        nothing is added for a part out of range.
 * @param seconds The time, in seconds, from `0` up.
 */
void prvsly_frame_part_add(enum prvsly_frame_part part, double seconds);

/**
 * @brief The time a part of showing the frames took since the last call,
 *        which starts it again from `0`.
 * @param part The part, `PRVSLY_FRAME_COPY` to `PRVSLY_FRAME_PICTURE`.
 * @return The time, in seconds, from `0` up; `0` for a part out of range.
 */
double prvsly_frame_part_take(enum prvsly_frame_part part);

/**
 * @brief The word the log names a part of showing the frames by.
 * @param part The part, any.
 * @return `"copy"`, `"overlay"`, `"capture"`, `"tasks"`, `"log"` or
 *         `"picture"`, in `prvsly_frame_part`'s order; `""` for a part out of
 *         range.
 */
const char *prvsly_frame_part_name(enum prvsly_frame_part part);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_PROFILE_PROFILE_H_ */
