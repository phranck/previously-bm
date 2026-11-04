/**
 * @file socket_redirect.h
 * @brief Makes the socket calls of the files it comes before the NeXT
 *        network's (`socket_calls.h`).
 *
 * Included before each of SLiRP's files (Previous's `src/slirp/` and
 * `src/slirp/rpc/`), with `-include` (`SOCKET_REDIRECT` in
 * `scripts/build/previous_library.mk`, for both boards and the desktop
 * simulator). The system's headers come first, so their declarations keep
 * their names; the macros only change the calls made after them. `fd_set`
 * and its `FD_*` macros become `prvsly_socket_set`'s, as descriptors here
 * are above `FD_SETSIZE`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_REDIRECT_H_
#define PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_REDIRECT_H_

/* <sys/socket.h> before <arpa/inet.h>, which names socklen_t on the Pi
   without including it. */
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <unistd.h>

#include "emulator/previous/sockets/socket_calls.h"

#undef FD_ZERO
#undef FD_SET
#undef FD_CLR
#undef FD_ISSET
/** A set of sockets here: `prvsly_socket_set`, one bit for each of the
 *  `PRVSLY_SOCKET_COUNT` sockets. */
#define fd_set prvsly_socket_set
/** Empties a set: every bit `0`. */
#define FD_ZERO(set) memset((set), 0, sizeof(prvsly_socket_set))
/** Puts a socket in: `prvsly_socket_set_put()` with `1`. */
#define FD_SET(fd, set) prvsly_socket_set_put((fd), (set), 1)
/** Takes a socket out: `prvsly_socket_set_put()` with `0`. */
#define FD_CLR(fd, set) prvsly_socket_set_put((fd), (set), 0)
/** Whether a socket is in: `prvsly_socket_set_has()`. */
#define FD_ISSET(fd, set) prvsly_socket_set_has((fd), (set))

/** `socket()`, as `prvsly_socket()`. */
#define socket(domain, type, protocol) prvsly_socket(domain, type, protocol)
/** `bind()`, as `prvsly_socket_bind()`. */
#define bind(fd, address, length) prvsly_socket_bind(fd, address, length)
/** `listen()`, as `prvsly_socket_listen()`. */
#define listen(fd, backlog) prvsly_socket_listen(fd, backlog)
/** `accept()`, as `prvsly_socket_accept()`. */
#define accept(fd, address, length) prvsly_socket_accept(fd, address, length)
/** `connect()`, as `prvsly_socket_connect()`. */
#define connect(fd, address, length) prvsly_socket_connect(fd, address, length)
/** `send()`, as `prvsly_socket_send()`. */
#define send(fd, data, length, flags) prvsly_socket_send(fd, data, length, flags)
/** `recv()`, as `prvsly_socket_recv()`. */
#define recv(fd, data, length, flags) prvsly_socket_recv(fd, data, length, flags)
/** `sendto()`, as `prvsly_socket_sendto()`. */
#define sendto(fd, data, length, flags, to, to_length) prvsly_socket_sendto(fd, data, length, flags, to, to_length)
/** `recvfrom()`, as `prvsly_socket_recvfrom()`. */
#define recvfrom(fd, data, length, flags, from, from_length) \
	prvsly_socket_recvfrom(fd, data, length, flags, from, from_length)
/** `shutdown()`, as `prvsly_socket_shutdown()`. */
#define shutdown(fd, how) prvsly_socket_shutdown(fd, how)
/** `setsockopt()`, as `prvsly_socket_setsockopt()`. */
#define setsockopt(fd, level, name, value, length) prvsly_socket_setsockopt(fd, level, name, value, length)
/** `getsockname()`, as `prvsly_socket_getsockname()`. */
#define getsockname(fd, address, length) prvsly_socket_getsockname(fd, address, length)
/** `select()`, as `prvsly_socket_select()`, which never waits. */
#define select(count, readable, writable, errors, timeout) prvsly_socket_select(count, readable, writable, errors, timeout)
/** `close()`, on a socket or a file, as `prvsly_socket_close()`. */
#define close(fd) prvsly_socket_close(fd)
/** `write()`, on a socket or a file, as `prvsly_socket_write()`. */
#define write(fd, data, length) prvsly_socket_write(fd, data, length)
/** `ioctl()`, as `prvsly_socket_ioctl()`. */
#define ioctl(...) prvsly_socket_ioctl(__VA_ARGS__)
/** `fcntl()`, on a socket or a file, as `prvsly_socket_fcntl()`. */
#define fcntl(...) prvsly_socket_fcntl(__VA_ARGS__)
/** `gethostname()`, as `prvsly_socket_gethostname()`. */
#define gethostname(name, length) prvsly_socket_gethostname(name, length)
/** `getaddrinfo()`, as `prvsly_socket_getaddrinfo()`, which looks up
 *  nothing. */
#define getaddrinfo(node, service, hints, result) prvsly_socket_getaddrinfo(node, service, hints, result)

#endif /* PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_REDIRECT_H_ */
