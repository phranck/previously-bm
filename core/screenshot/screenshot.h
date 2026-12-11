/**
 * @file screenshot.h
 * @brief The NeXT's screen as a display shows it, and as a binary PPM image.
 *
 * One conversion for the desktop simulator's screenshots and live page
 * (`boards/desktop/picture/`) and the Pi's capture of its display, which the
 * admin and the test endpoint read (`screen_capture.hpp`), so that the same screen gives the same
 * bytes on both: `tests/pi/screens.py` compares parts of these images by
 * their SHA-1 for `tests/desktop/run.py` and `tests/pi/testloop.py`. A
 * picture shown in place of the emulator's, such as the Control Board's, is what
 * all of them show while it is there (`prvsly_screen_shown()`). The pixels'
 * layout is `core/picture/rgb565.h`'s.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SCREENSHOT_SCREENSHOT_H_
#define PRVSLY_CORE_SCREENSHOT_SCREENSHOT_H_

#include "core/picture/replacement.h"
#include "core/picture/rgb565.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/** @brief The PPM's limits. */
enum {
	/** The most bytes a PPM header (`"P6\n<width> <height>\n<maximum>\n"`)
	    takes: `32`. `prvsly_screenshot_ppm_size()` sets this much aside for
	    it, and `prvsly_screenshot_ppm()` writes no image whose header
	    would not fit in the room it is given. */
	PRVSLY_PPM_HEADER_MAX = 32,
	/** The largest width or height converted: `8192`, far above the
	    NeXT's 1120x832, which keeps every size below from overflowing. A
	    side above it, or below `1`, makes both functions give `0`. */
	PRVSLY_PPM_SIDE_MAX = 8192,
	/** A pixel's bytes in the PPM: `3`, its red, green and blue. */
	PRVSLY_PPM_BYTES_PER_PIXEL = 3,
	/** A channel's largest value in the PPM: `255`, written into the
	    header as its maximum. Each channel of a pixel is scaled up to it. */
	PRVSLY_PPM_CHANNEL_MAX = 255
};

/**
 * @brief An area of an RGB565 picture: the part of the emulator's frame
 *        buffer shown, or a picture shown in place of it.
 *
 * `prvsly_screen_shown()` says which one a display shows, and the desktop
 * simulator's screenshots and live page and the Pi's test endpoint read that
 * one.
 */
struct prvsly_screen {
	/** The picture, RGB565 as `core/picture/rgb565.h` lays it out, its
	    rows `pitch` pixels apart; `NULL` before it is there. */
	const uint16_t *pixels;
	/** Its pixels a row, at least `left` plus `width`. */
	int pitch;
	/** Its rows, at least `top` plus `height`, so no row past the buffer is
	    read. */
	int rows;
	/** The area's left column, from `0`. */
	int left;
	/** Its top row, from `0`. */
	int top;
	/** Its columns, from `1`. */
	int width;
	/** Its rows, from `1`. */
	int height;
};

/**
 * @brief The most bytes prvsly_screenshot_ppm() writes for a size.
 *
 * The desktop simulator and the test endpoint size their buffers by it
 * before they convert.
 *
 * @param width The columns, from `1` to `PRVSLY_PPM_SIDE_MAX`.
 * @param height The rows, from `1` to `PRVSLY_PPM_SIDE_MAX`.
 * @return `PRVSLY_PPM_HEADER_MAX` plus `PRVSLY_PPM_BYTES_PER_PIXEL` bytes a
 *         pixel, or `0` if either side is outside its range.
 */
static inline unsigned prvsly_screenshot_ppm_size(int width, int height)
{
	if (width <= 0 || height <= 0 || width > PRVSLY_PPM_SIDE_MAX ||
	    height > PRVSLY_PPM_SIDE_MAX)
		return 0;
	return (unsigned) PRVSLY_PPM_HEADER_MAX +
	       (unsigned) width * (unsigned) height * (unsigned) PRVSLY_PPM_BYTES_PER_PIXEL;
}

/**
 * @brief A color scaled to a PPM channel.
 * @param value The color, from `0` to @p maximum.
 * @param maximum Its largest value: `PRVSLY_RGB565_RED_MAX`,
 *        `PRVSLY_RGB565_GREEN_MAX` or `PRVSLY_RGB565_BLUE_MAX`; never `0`.
 * @return It from `0` to `PRVSLY_PPM_CHANNEL_MAX`, rounded down: `0` stays
 *         `0`, and @p maximum becomes `PRVSLY_PPM_CHANNEL_MAX`.
 */
static inline unsigned char prvsly_ppm_channel(unsigned value, unsigned maximum)
{
	return (unsigned char) (value * (unsigned) PRVSLY_PPM_CHANNEL_MAX / maximum);
}

/**
 * @brief Whether an area lies whole inside a frame buffer, every row from its
 *        left column to its right.
 *
 * `prvsly_screenshot_ppm()` converts only such an area, and the desktop
 * simulator's live page reads only such a one (`SimPicture::Shown()`).
 *
 * @param pitch The frame buffer's pixels a row, any.
 * @param rows Its rows, any.
 * @param left The area's left column, any.
 * @param top Its top row, any.
 * @param width Its columns, any.
 * @param height Its rows, any.
 * @return `1` if @p left and @p top are `0` or more, @p width and @p height
 *         `1` or more, and the area ends within @p pitch and @p rows; `0`
 *         otherwise. Nothing is added that could overflow.
 */
static inline int prvsly_screenshot_area_fits(int pitch, int rows, int left, int top,
                                              int width, int height)
{
	return left >= 0 && top >= 0 && width > 0 && height > 0 && left <= pitch &&
	       width <= pitch - left && top <= rows && height <= rows - top;
}

/**
 * @brief What a display shows: a picture in place of the emulator's while
 *        there is one, else the part of the frame buffer shown.
 *
 * The picture is shown whole, at its own size, as the Control Board's 800 by
 * 600 is.
 *
 * @param frame The part of the emulator's frame buffer shown, any.
 * @param replacement The picture in place of it, any; one that isn't there
 *        (`prvsly_replacement_present()`) leaves the frame buffer's part.
 * @return The picture, from its first pixel, `width` by `height` with its
 *         rows `width` apart; or @p frame as it is.
 */
static inline struct prvsly_screen prvsly_screen_shown(const struct prvsly_screen *frame,
                                                       const struct prvsly_replacement *replacement)
{
	if (!prvsly_replacement_present(replacement))
		return *frame;
	const struct prvsly_screen shown = {.pixels = replacement->pixels,
	                                    .pitch = replacement->width,
	                                    .rows = replacement->height,
	                                    .left = 0,
	                                    .top = 0,
	                                    .width = replacement->width,
	                                    .height = replacement->height};
	return shown;
}

/**
 * @brief Writes an area of a picture as a binary PPM.
 *
 * Each channel is scaled from its 5 or 6 bits to `0` to `255`.
 *
 * @param screen The picture and the area of it, each side of the area from
 *        `1` to `PRVSLY_PPM_SIDE_MAX`; what a display shows is
 *        `prvsly_screen_shown()`.
 * @param out Where the PPM goes.
 * @param size The bytes @p out holds; `prvsly_screenshot_ppm_size()` of the
 *        area is always enough.
 * @return The bytes written, or `0` if the picture isn't there, a side, the
 *         area's left column or top row is out of range, the area doesn't lie
 *         whole inside the picture, or @p size is too small for the image.
 */
static inline unsigned prvsly_screenshot_ppm(const struct prvsly_screen *screen,
                                             unsigned char *out, unsigned size)
{
	if (screen->pixels == NULL ||
	    prvsly_screenshot_ppm_size(screen->width, screen->height) == 0 ||
	    !prvsly_screenshot_area_fits(screen->pitch, screen->rows, screen->left, screen->top,
	                                 screen->width, screen->height))
		return 0;
	const int header = snprintf((char *) out, size, "P6\n%d %d\n%d\n", screen->width,
	                            screen->height, PRVSLY_PPM_CHANNEL_MAX);
	if (header < 0 || (unsigned) header >= size)
		return 0;
	const unsigned needed = (unsigned) header + (unsigned) screen->width *
	                                                (unsigned) screen->height *
	                                                (unsigned) PRVSLY_PPM_BYTES_PER_PIXEL;
	if (needed > size)
		return 0;
	unsigned char *cursor = out + header;
	for (int row = screen->top; row < screen->top + screen->height; row++)
		for (int column = screen->left; column < screen->left + screen->width; column++) {
			const unsigned color =
			    screen->pixels[(size_t) row * (size_t) screen->pitch + (size_t) column];
			*cursor++ = prvsly_ppm_channel((color >> PRVSLY_RGB565_RED_SHIFT) &
			                               PRVSLY_RGB565_RED_MAX, PRVSLY_RGB565_RED_MAX);
			*cursor++ = prvsly_ppm_channel((color >> PRVSLY_RGB565_GREEN_SHIFT) &
			                               PRVSLY_RGB565_GREEN_MAX, PRVSLY_RGB565_GREEN_MAX);
			*cursor++ = prvsly_ppm_channel(color & PRVSLY_RGB565_BLUE_MAX,
			                               PRVSLY_RGB565_BLUE_MAX);
		}
	return needed;
}

#endif /* PRVSLY_CORE_SCREENSHOT_SCREENSHOT_H_ */
