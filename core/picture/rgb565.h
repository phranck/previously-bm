/**
 * @file rgb565.h
 * @brief Where red, green and blue lie in an RGB565 pixel, for C and C++.
 *
 * An RGB565 pixel is 16 bits: red in bits 15:11, green in 10:5, blue in 4:0.
 * The emulator draws its picture in them. The screenshot reads its channels
 * back (`core/screenshot/screenshot.h`), and `core/picture/rgb565.hpp`
 * widens a pixel for the screens and narrows a color into one, both through
 * these macros. They are macros because `screenshot.h` is C.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_RGB565_H_
#define PRVSLY_CORE_PICTURE_RGB565_H_

/* Unsigned, as they take part in bitwise operations; a C enum's constants
   are int. */

/** Red's lowest bit: `11u`. Red is shifted down by it to be read, and up by
    it to be placed. */
#define PRVSLY_RGB565_RED_SHIFT 11u
/** Green's lowest bit: `5u`. Green is shifted down by it to be read, and up
    by it to be placed. Blue's is bit `0`. */
#define PRVSLY_RGB565_GREEN_SHIFT 5u
/** The largest red, `0x1fu`: its five bits set. A pixel's red runs from `0`
    to it. */
#define PRVSLY_RGB565_RED_MAX 0x1fu
/** The largest green, `0x3fu`: its six bits set. A pixel's green runs from
    `0` to it. */
#define PRVSLY_RGB565_GREEN_MAX 0x3fu
/** The largest blue, `0x1fu`: its five bits set. A pixel's blue runs from
    `0` to it. */
#define PRVSLY_RGB565_BLUE_MAX 0x1fu

#endif /* PRVSLY_CORE_PICTURE_RGB565_H_ */
