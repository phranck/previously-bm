/**
 * @file next_screen.h
 * @brief The NeXT's display in the machine's frame buffer.
 *
 * The machine (`emulator/previous/machine/front_end.cpp`) gives the frame
 * buffer once, then has what changed of the NeXT's display copied into it
 * once each display refresh (`screen_calls.cpp`, `screen_copy.hpp`).
 *
 * This header is C, for the emulator's C as much as its C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SCREEN_NEXT_SCREEN_H_
#define PRVSLY_EMULATOR_PREVIOUS_SCREEN_NEXT_SCREEN_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The NeXT's display's width in pixels: `1120`, its MegaPixel Display's.
 *  The front end asks the board for a frame buffer this wide and shows this
 *  much of it (`prvsly_picture_open` and `prvsly_picture_view` in
 *  `emulator/previous/machine/front_end.cpp`), the copy converts this many
 *  pixels a line (`prvsly::kNextScreenWidth`), and Previous's tablet and
 *  screenshots take it as the screen's width (`screen_w` and `NeXT_SCRN_W`
 *  in `screen_calls.cpp`). */
#define PRVSLY_NEXT_SCREEN_WIDTH 1120
/** Its height: `832` lines, used in the same places as the width
 *  (`prvsly::kNextScreenHeight`, `screen_h`, `NeXT_SCRN_H`). */
#define PRVSLY_NEXT_SCREEN_HEIGHT 832
/** Its width over its height, about `1.346`: the MegaPixel Display's pixels
 *  are square. The front end multiplies it by the `aspect` setting for the
 *  picture's shape on the screen (`ApplyView` in
 *  `emulator/previous/machine/front_end.cpp`). */
#define PRVSLY_NEXT_SCREEN_ASPECT ((double) PRVSLY_NEXT_SCREEN_WIDTH / PRVSLY_NEXT_SCREEN_HEIGHT)

/**
 * @brief Gives the frame buffer the NeXT's display is copied into, and has
 *        all of it copied next time.
 *
 * The front end gives it the board's frame buffer as the emulator starts
 * (`prvsly_next_main` in `emulator/previous/machine/front_end.cpp`).
 *
 * @param pixels The frame buffer, RGB565, `PRVSLY_NEXT_SCREEN_HEIGHT` lines;
 *        `NULL` leaves the copies without one, and they copy nothing.
 * @param pitch The pixels from one line's start to the next's, at least
 *        `PRVSLY_NEXT_SCREEN_WIDTH`; a smaller one leaves the copies without
 *        a frame buffer, as `NULL` does.
 */
void prvsly_next_screen_attach(uint16_t *pixels, int pitch);

/**
 * @brief Copies what changed of the NeXT's display to the frame buffer, or
 *        blanks it once while the NeXT shows nothing.
 *
 * The NeXT shows nothing while Previous's video is off (`Video_Enabled` in
 * `video.c`). The colour or monochrome format and the Turbo's lines come
 * from Previous's `bColor` and `bTurbo`. The front end copies with `0` for
 * each frame it shows, and with `1` after the menu, after its own area was
 * shown and after a change of the video settings
 * (`emulator/previous/machine/front_end.cpp`).
 *
 * @param force `0` to copy the lines that changed; any other value to copy
 *        all of them, and to blank again while the NeXT shows nothing.
 * @return `1` if anything was copied or blanked, `0` if not, and `0`
 *         without a frame buffer.
 */
int prvsly_next_screen_copy(int force);

/**
 * @brief Has the lines something drew over copied next time, changed or
 *        not.
 *
 * The front end calls it with the rows its notifications covered, after it
 * drew them (`ShowFrame` in `emulator/previous/machine/front_end.cpp`). A
 * later call before the copy replaces it.
 *
 * @param first The first line, from the top, any; less than `0` is the top.
 * @param count How many from it, any; `0` or less are none, and those past
 *        `PRVSLY_NEXT_SCREEN_HEIGHT` are left out.
 */
void prvsly_next_screen_redraw_rows(int first, int count);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_SCREEN_NEXT_SCREEN_H_ */
