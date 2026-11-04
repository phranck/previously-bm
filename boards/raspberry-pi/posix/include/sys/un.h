/**
 * @file un.h
 * @brief Unix-domain socket addresses, for SLiRP on the Pi, whose C
 *        library has no `<sys/un.h>`.
 *
 * SLiRP (Previous's `src/slirp/`) includes `<sys/un.h>` for its X and
 * terminal redirections, which open Unix-domain sockets (`misc.c`); the
 * NeXT's network never opens one, since its sockets refuse `AF_UNIX` with
 * `EAFNOSUPPORT` (`emulator/previous/sockets/`), but the code has to build.
 * The board's build puts this folder on SLiRP's include path
 * (`scripts/build/kernel.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_UN_H_
#define PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_UN_H_

#include <sys/socket.h>

#ifndef AF_UNIX
/** The address family of Unix-domain sockets: `1`, as Linux and BSD number
 *  it, where the C library has none. */
#define AF_UNIX 1
#endif

/** The bytes of a Unix-domain socket's path, its NUL among them: `108`, as
 *  Linux has them. It sizes `sockaddr_un::sun_path`. */
#define PRVSLY_SUN_PATH_BYTES 108

/** @brief A Unix-domain socket's address. */
struct sockaddr_un {
	/** `AF_UNIX`. */
	sa_family_t sun_family;
	/** The socket's path and its NUL, up to `108` bytes. */
	char sun_path[PRVSLY_SUN_PATH_BYTES];
};

#endif /* PRVSLY_BOARDS_RASPBERRY_PI_POSIX_SYS_UN_H_ */
