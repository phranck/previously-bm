/**
 * @file replacement.h
 * @brief A picture shown in place of the emulator's, for C and C++.
 *
 * The Control Board shows its picture this way (`prvsly_picture_replace()` in
 * `host/picture.h`): in the middle of the screen, its border color around it,
 * so that nothing of NeXTSTEP shows beside a menu that looks like it. Each
 * board shows it on its
 * display, and the screenshots show it instead of the emulator's
 * (`core/screenshot/screenshot.h`). It is C because `host/picture.h` and
 * `screenshot.h` are.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_REPLACEMENT_H_
#define PRVSLY_CORE_PICTURE_REPLACEMENT_H_

#include <stddef.h>
#include <stdint.h>

/** @brief The picture's limits. */
enum {
	/** The largest width or height a picture in place of the emulator's
	    has: `4096`, the widest display the firmware's framebuffer takes.
	    It keeps the picture's pixels times four bytes far below 2^32. A
	    picture with a side above it, or below `1`, is none. */
	PRVSLY_REPLACEMENT_SIDE_MAX = 4096
};

/**
 * @brief A picture shown in place of the emulator's.
 *
 * A zeroed one is no picture, and the emulator's is shown.
 */
struct prvsly_replacement {
	/** Its pixels, RGB565 as `core/picture/rgb565.h` lays it out, its rows
	    one after another; `NULL` for no picture. */
	const uint16_t *pixels;
	/** Its columns, from `1` to `PRVSLY_REPLACEMENT_SIDE_MAX`; with any
	    other there is no picture. */
	int width;
	/** Its rows, likewise. */
	int height;
	/** The color around it, RGB565, wherever the screen is larger than the
	    picture at the whole multiple of its size it is shown at; `0`, black,
	    in a zeroed one. The Control Board gives its desk's purple, so the screen
	    shows no black beside the desk. Screenshots show the picture alone. */
	uint16_t border;
};

/**
 * @brief Whether a picture in place of the emulator's is there.
 * @param replacement The picture, any.
 * @return `1` if it has pixels and both its sides are from `1` to
 *         `PRVSLY_REPLACEMENT_SIDE_MAX`; `0` otherwise.
 */
static inline int prvsly_replacement_present(const struct prvsly_replacement *replacement)
{
	return replacement->pixels != NULL && replacement->width > 0 && replacement->height > 0 &&
	       replacement->width <= PRVSLY_REPLACEMENT_SIDE_MAX &&
	       replacement->height <= PRVSLY_REPLACEMENT_SIDE_MAX;
}

#endif /* PRVSLY_CORE_PICTURE_REPLACEMENT_H_ */
