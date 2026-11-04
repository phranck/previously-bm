/**
 * @file notification_front.h
 * @brief The notifications over the NeXT's picture on the emulator's thread,
 *        as the mockup has them.
 *
 * A test kernel shows them in place of the line of `src/port/osd.c`
 * (`prvsly_front_notify()`, `prvsly_front_draw_notification()` and
 * `prvsly_front_notification_rows()` in
 * `emulator/previous/machine/front_calls.h`): a stack at the top right of the
 * NeXT's picture, drawn into it in the NeXT's own pixels
 * (`notification_picture.hpp`), each notification gone after 3 s
 * (`notifications.hpp`).
 *
 * This header is C, for the front end's C as much as the interface's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_NOTIFICATION_FRONT_H_
#define PRVSLY_INTERFACE_F12_NOTIFICATION_FRONT_H_

#include "emulator/previous/machine/front_calls.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Shows a notification, or rewrites the one of the same kind and
 *        headline, as `prvsly_front_notify()` asks.
 * @param notification What it tells of, valid while the call runs; `NULL`
 *        shows nothing.
 */
void prvsly_f12_notify(const struct prvsly_notification *notification);

/**
 * @brief Draws the notifications standing into the NeXT's picture, once a
 *        frame, as `prvsly_front_draw_notification()` asks, and lets those go
 *        whose seconds are up.
 * @param pixels The frame buffer, RGB565; `NULL` draws nothing.
 * @param pitch Its pixels from line to line, at least @p width.
 * @param width The picture's width, from `1` up.
 * @param height Its height, from `1` up.
 * @return `1` if it drew, or the last one just went, and the front end has
 *         the rows `prvsly_f12_notification_rows()` gives copied again; `0`
 *         with nothing shown now or a frame before, and for a frame buffer it
 *         can't draw into.
 */
int prvsly_f12_draw_notifications(uint16_t *pixels, int pitch, int width, int height);

/**
 * @brief The rows the notifications covered as they were last drawn and the
 *        time before, as `prvsly_front_notification_rows()` asks.
 * @param height The picture's height; no row past it is given.
 * @return Those rows; none before anything was drawn.
 */
struct prvsly_rows prvsly_f12_notification_rows(int height);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_INTERFACE_F12_NOTIFICATION_FRONT_H_ */
