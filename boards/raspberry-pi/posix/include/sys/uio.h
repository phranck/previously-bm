/**
 * @file uio.h
 * @brief Scatter and gather buffers, for SLiRP on the Pi, whose C library
 *        has no `<sys/uio.h>`.
 *
 * SLiRP (Previous's `src/slirp/`) includes `<sys/uio.h>` for `struct iovec`,
 * which newlib for Circle's `<sys/socket.h>` names without defining; its
 * `socket.c` fills them to read into and write from its buffers. The
 * board's build puts this folder on the include path of Previous's files
 * and the emulator's (`scripts/build/kernel.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_UIO_H_
#define PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_UIO_H_

#include <stddef.h>

/** @brief A buffer, one of several read or written in one call (POSIX). */
struct iovec {
	void *iov_base; /**< Where it begins; any address. */
	size_t iov_len; /**< Its bytes, from `0` up. */
};

#endif /* PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_UIO_H_ */
