/**
 * @file i860cfg.h
 * @brief Messages between the NeXTdimension board and its i860.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860CFG_H_
#define PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860CFG_H_

#define MSG_LOWER_INTR 0x01   ///< Deasserts the external interrupt.
#define MSG_RAISE_INTR 0x02   ///< Asserts the external interrupt.
#define MSG_DISPLAY_BLANK 0x04  ///< Blanks the NeXTdimension display.
#define MSG_VIDEO_BLANK 0x08  ///< Blanks the NeXTdimension video source.
#define MSG_I860_RESET 0x10   ///< Resets the i860.
#define MSG_DBG_BREAK 0x20    ///< Pauses the i860 for a debugger break.

#endif  // PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860CFG_H_
