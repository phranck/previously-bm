/**
 * @file ioctl.h
 * @brief The socket requests of `ioctl()`, for SLiRP on the Pi, whose C
 *        library has no `<sys/ioctl.h>`.
 *
 * SLiRP (Previous's `src/slirp/`) asks a socket not to wait and how much it
 * can read with `ioctl()`, which the NeXT network's sockets answer
 * (`prvsly_socket_ioctl` in `emulator/previous/sockets/socket_calls.h`).
 * The requests have BSD's numbers. The board's build puts this folder on the
 * include path of Previous's files and the emulator's
 * (`scripts/build/kernel.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_IOCTL_H_
#define PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_IOCTL_H_

/** Sets whether a socket waits: `0x8004667e`, BSD's `_IOW('f', 126, int)`.
 *  The NeXT network's sockets never wait, so it changes nothing there. */
#define FIONBIO 0x8004667eUL
/** The bytes a socket can read now: `0x4004667f`, BSD's
 *  `_IOR('f', 127, int)`; the NeXT network's sockets write them to the
 *  `int` after it. Any other request is refused with `EINVAL`. */
#define FIONREAD 0x4004667fUL

#endif /* PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_IOCTL_H_ */
