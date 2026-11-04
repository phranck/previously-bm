/**
 * @file boot_front.h
 * @brief The boot screen on the emulator's thread: the board and the
 *        wordmark over the NeXT's picture while the NeXT starts behind them.
 *
 * A test kernel shows it once a run, from the NeXT's first frame on
 * (`prvsly_front_boot_frame()` in `emulator/previous/machine/front_calls.h`),
 * as phranck set it on November 1, 2026 (`docs/f12-mockup/boot.html`): off,
 * still or animated as `boot_screen` says, standing for `boot_screen_time`
 * (`core/settings/settings.h`).
 *
 * This header is C, for the front end's C as much as the interface's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_BOOT_BOOT_FRONT_H_
#define PRVSLY_INTERFACE_BOOT_BOOT_FRONT_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Draws the boot screen's next frame over the NeXT's picture, once a
 *        frame, as `prvsly_front_boot_frame()` asks.
 *
 * The first call reads the settings, the display's size and the board, and
 * starts the boot screen's time; each call draws the frame for the time
 * since then and shows it in place of the NeXT's picture
 * (`prvsly_picture_replace()`), the NeXT running on behind it. Once its
 * time is up, or with `boot_screen` off, the NeXT's picture shows again and
 * every later call does nothing.
 *
 * The picture is laid out for a screen about `540` rows tall, next4's `600`
 * among them, where phranck set it: a taller screen draws it at the whole
 * multiple that keeps it about that tall, `2` on `1080` rows.
 *
 * A screen shows nothing for a while after the display changed its mode, as
 * the kernel changes it as the emulator starts: next4's showed none of the
 * board's flight in 1.3 s after one. So its time starts no earlier than
 * `3` s after a change, and until then it shows its first frame, black.
 *
 * @param mode_changed When the display last changed its mode, in seconds
 *        (`prvsly_time()`); `0` if it never did, and the boot screen's time
 *        starts with its first frame.
 */
void prvsly_boot_frame(double mode_changed);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_INTERFACE_BOOT_BOOT_FRONT_H_ */
