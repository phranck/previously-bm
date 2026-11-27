/**
 * @file socket_calls.h
 * @brief The sockets of the NeXT's network: BSD's calls, on descriptors of
 *        their own.
 *
 * SLiRP (Previous's `src/slirp/`) turns the NeXT's connections into the
 * machine's, and Previous's own servers (`src/slirp/rpc/`) listen on
 * 127.0.0.1, where SLiRP passes them the NeXT's requests. Both use BSD
 * sockets, and `socket_redirect.h` makes their calls these. A socket's
 * descriptor is `PRVSLY_SOCKET_FIRST` or above; `prvsly_socket_write()`,
 * `prvsly_socket_close()` and `prvsly_socket_fcntl()` hand any other to the
 * C library, as the NFS server's files are.
 *
 * Why not the C library's sockets: on the Pi they are circle-newlib's,
 * which can't reach the machine itself (Previous's servers are on
 * 127.0.0.1), wait in `connect()`, which SLiRP must not, and hold the lock
 * on the table of open files while they wait (`host/networking.h`). Here
 * 127.0.0.1 is in memory, the rest goes to the machine's TCP and UDP
 * (`host/networking.h`), and nothing waits (`socket_table.hpp`). Errors
 * come back as BSD's calls give them, `-1` with `errno` set; the codes
 * each call can set are `SocketTable`'s (`socket_table.hpp`).
 *
 * This header is C, for Previous's C as much as the emulator's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_CALLS_H_
#define PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_CALLS_H_

#include <netdb.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The first descriptor of a socket here: `1024`. Sockets take `1024` to
 *  `1279`, and the calls here take any descriptor below as one of the C
 *  library's files. */
#define PRVSLY_SOCKET_FIRST 1024
/** The sockets there can be at once: `256`. One more fails with `EMFILE`
 *  (`prvsly::SocketTable::kSockets`), and a set holds a bit for each. */
#define PRVSLY_SOCKET_COUNT 256
/** The bits a word of a `prvsly_socket_set` holds: `32`, so a set has
 *  `8` words. */
#define PRVSLY_SOCKET_SET_BITS 32U

/** @brief A set of sockets, for `prvsly_socket_select()`, in place of
 *         `fd_set`; SLiRP's `fd_set` is this one (`socket_redirect.h`). */
typedef struct prvsly_socket_set {
	/** One bit a socket, from `PRVSLY_SOCKET_FIRST`: bit `n % 32` of word
	    `n / 32` for the socket at place `n`, `1` while it is in the set.
	    All `0`, an empty set, as `FD_ZERO` leaves it. */
	uint32_t bits[PRVSLY_SOCKET_COUNT / PRVSLY_SOCKET_SET_BITS];
} prvsly_socket_set;

/**
 * @brief A socket's place in a set.
 * @param fd The descriptor, any.
 * @return Its place, `0` to `PRVSLY_SOCKET_COUNT` less one for a descriptor
 *         from `PRVSLY_SOCKET_FIRST` to `1279`; `-1` for any other, which is
 *         no socket here.
 */
static inline int prvsly_socket_index(int fd)
{
	return fd >= PRVSLY_SOCKET_FIRST && fd < PRVSLY_SOCKET_FIRST + PRVSLY_SOCKET_COUNT ? fd - PRVSLY_SOCKET_FIRST : -1;
}

/**
 * @brief Puts a socket into a set, or takes it out: SLiRP's `FD_SET` and
 *        `FD_CLR` (`socket_redirect.h`).
 * @param fd The descriptor; nothing for one that is no socket here.
 * @param set The set; nothing for `NULL`.
 * @param in Any value but `0` to put it in, `0` to take it out.
 */
static inline void prvsly_socket_set_put(int fd, prvsly_socket_set *set, int in)
{
	const int index = prvsly_socket_index(fd);
	if (set == NULL || index < 0)
		return;
	const unsigned place = (unsigned) index;
	const uint32_t bit = 1U << (place % PRVSLY_SOCKET_SET_BITS);
	if (in)
		set->bits[place / PRVSLY_SOCKET_SET_BITS] |= bit;
	else
		set->bits[place / PRVSLY_SOCKET_SET_BITS] &= ~bit;
}

/**
 * @brief Whether a socket is in a set: SLiRP's `FD_ISSET`.
 * @param fd The descriptor, any.
 * @param set The set, or `NULL`.
 * @return `1` if it is; `0` if not, for `NULL`, and for a descriptor that is
 *         no socket here.
 */
static inline int prvsly_socket_set_has(int fd, const prvsly_socket_set *set)
{
	const int index = prvsly_socket_index(fd);
	if (set == NULL || index < 0)
		return 0;
	const unsigned place = (unsigned) index;
	return (int) ((set->bits[place / PRVSLY_SOCKET_SET_BITS] >> (place % PRVSLY_SOCKET_SET_BITS)) & 1U);
}

/**
 * @brief `socket()`: a new socket.
 * @param domain `AF_INET`; any other is refused with `EAFNOSUPPORT` (no raw
 *        sockets, so no ping).
 * @param type `SOCK_STREAM` for TCP or `SOCK_DGRAM` for UDP; any other is
 *        refused with `EAFNOSUPPORT`.
 * @param protocol Not looked at.
 * @return The descriptor, from `PRVSLY_SOCKET_FIRST` up; or `-1` with
 *         `errno`, `EMFILE` when all `PRVSLY_SOCKET_COUNT` are open.
 */
int prvsly_socket(int domain, int type, int protocol);

/**
 * @brief `bind()`: gives a socket its address.
 * @param fd The socket; any other descriptor fails with `EBADF`.
 * @param address Its address, `AF_INET`; any other, or `NULL`, fails with
 *        `EINVAL`. Port `0` for one chosen here, from `49152` up. Sockets
 *        here reach a socket bound to 127.0.0.0/8 or to `INADDR_ANY` on its
 *        port.
 * @param length The address's bytes, at least a `sockaddr_in`'s, or it fails
 *        with `EINVAL`.
 * @return `0`, or `-1` with `errno`.
 */
int prvsly_socket_bind(int fd, const struct sockaddr *address, socklen_t length);

/**
 * @brief `listen()`: has a TCP socket take connections.
 * @param fd The socket.
 * @param backlog Not looked at: up to `16` wait
 *        (`prvsly::SocketTable::kWaitingConnections`).
 * @return `0`, or `-1` with `errno`.
 */
int prvsly_socket_listen(int fd, int backlog);

/**
 * @brief `accept()`: takes a connection that waits, without waiting.
 * @param fd The listening socket.
 * @param address Where the other end's address goes; `NULL` for nowhere.
 * @param length The bytes @p address holds, then its length; `NULL` writes
 *        no address.
 * @return The connection's descriptor, or `-1` with `errno` (`EAGAIN` for
 *         none).
 */
int prvsly_socket_accept(int fd, struct sockaddr *address, socklen_t *length);

/**
 * @brief `connect()`: connects a socket, without waiting.
 *
 * SLiRP connects a socket for each connection the NeXT makes. A connection
 * outside 127.0.0.0/8 is made in the background, and the socket turns
 * writable in `prvsly_socket_select()` once it is made or has failed.
 *
 * @param fd The socket.
 * @param address Where to, `AF_INET`; any other, or `NULL`, fails with
 *        `EINVAL`.
 * @param length The address's bytes, at least a `sockaddr_in`'s.
 * @return `0` when connected (a UDP socket, or 127.0.0.1), or `-1` with
 *         `errno`: `EINPROGRESS` while a TCP connection out is made in the
 *         background.
 */
int prvsly_socket_connect(int fd, const struct sockaddr *address, socklen_t length);

/**
 * @brief `send()`: sends on a connected socket, without waiting.
 * @param fd The socket.
 * @param data What to send; `NULL` counts as no bytes.
 * @param length Its bytes.
 * @param flags Not looked at.
 * @return The bytes taken, or `-1` with `errno` (`EAGAIN` while none fit).
 */
ssize_t prvsly_socket_send(int fd, const void *data, size_t length, int flags);

/**
 * @brief `recv()`: takes what arrived, without waiting.
 * @param fd The socket.
 * @param data Where it goes; `NULL` counts as no room.
 * @param length The bytes @p data holds.
 * @param flags Not looked at.
 * @return The bytes, `0` at the end of a connection, or `-1` with `errno`
 *         (`EAGAIN` while nothing is there).
 */
ssize_t prvsly_socket_recv(int fd, void *data, size_t length, int flags);

/**
 * @brief `sendto()`: sends a datagram, without waiting.
 * @param fd The socket.
 * @param data The datagram; `NULL` counts as no bytes.
 * @param length Its bytes.
 * @param flags Not looked at.
 * @param to Where to; `NULL` for where `connect()` said. Any address but
 *        `AF_INET` fails with `EINVAL`.
 * @param to_length The address's bytes, at least a `sockaddr_in`'s.
 * @return The bytes, or `-1` with `errno`.
 */
ssize_t prvsly_socket_sendto(int fd, const void *data, size_t length, int flags, const struct sockaddr *to,
                             socklen_t to_length);

/**
 * @brief `recvfrom()`: takes a datagram that arrived, without waiting.
 * @param fd The socket.
 * @param data Where it goes, cut to fit.
 * @param length The bytes @p data holds.
 * @param flags Not looked at.
 * @param from Where its sender's address goes; `NULL` for nowhere.
 * @param from_length The bytes @p from holds, then its length; `NULL`
 *        writes no address.
 * @return The bytes, or `-1` with `errno` (`EAGAIN` while nothing is
 *         there).
 */
ssize_t prvsly_socket_recvfrom(int fd, void *data, size_t length, int flags, struct sockaddr *from,
                               socklen_t *from_length);

/**
 * @brief `shutdown()`: ends a TCP connection's sending, so the other end
 *        reads to its end, and keeps the socket for receiving.
 *
 * A connection on 127.0.0.1 ends inside the socket table; a connection out
 * ends the sending of the machine's connection (`SocketTable::Shutdown()`).
 *
 * @param fd The socket.
 * @param how `SHUT_WR` or `SHUT_RDWR` end the sending; `SHUT_RD` does
 *        nothing.
 * @return `0`, or `-1` with `errno`.
 */
int prvsly_socket_shutdown(int fd, int how);

/**
 * @brief `setsockopt()`: every option is taken and none does anything.
 * @param fd The socket.
 * @param level Not looked at.
 * @param name Not looked at.
 * @param value Not looked at.
 * @param length Not looked at.
 * @return `0`, or `-1` with `errno` `EBADF` for a descriptor that is no
 *         open socket.
 */
int prvsly_socket_setsockopt(int fd, int level, int name, const void *value, socklen_t length);

/**
 * @brief `getsockname()`: a socket's own address.
 *
 * Previous's servers learn the port they were given by it
 * (`OpenLoopback` in `emulator/previous/network/server_sockets.cpp`).
 *
 * @param fd The socket.
 * @param address Where it goes; `NULL` for nowhere.
 * @param length The bytes @p address holds, then its length.
 * @return `0`, or `-1` with `errno`.
 */
int prvsly_socket_getsockname(int fd, struct sockaddr *address, socklen_t *length);

/**
 * @brief `select()`: which sockets are ready now, without waiting.
 *
 * The network's poll asks it about SLiRP's sockets once a tick
 * (`prvsly_next_network_poll` in
 * `emulator/previous/network/slirp_calls.cpp`). It first takes up the
 * connections out the background has finished
 * (`prvsly::SocketTable::Reap`).
 *
 * @param count One more than the highest descriptor asked about; only
 *        sockets below it, and below `PRVSLY_SOCKET_FIRST` plus
 *        `PRVSLY_SOCKET_COUNT`, are looked at.
 * @param read_set The sockets to read from; then those that can be.
 *        `NULL` asks about none.
 * @param write_set The sockets to write to; then those that can be.
 *        `NULL` asks about none.
 * @param error_set Emptied: no socket has an exceptional condition.
 * @param timeout Not looked at: `select()` never waits.
 * @return How many are ready, each socket counted once for reading and once
 *         for writing.
 */
int prvsly_socket_select(int count, prvsly_socket_set *read_set, prvsly_socket_set *write_set, prvsly_socket_set *error_set,
                         struct timeval *timeout);

/**
 * @brief `close()`: closes a socket, or hands a file to the C library.
 * @param fd The descriptor: a socket from `PRVSLY_SOCKET_FIRST` up, a file
 *        below.
 * @return `0`, or `-1` with `errno`.
 */
int prvsly_socket_close(int fd);

/**
 * @brief `write()`: sends on a socket, or hands a file to the C library.
 * @param fd The descriptor: a socket from `PRVSLY_SOCKET_FIRST` up, a file
 *        below.
 * @param data What to write.
 * @param length Its bytes.
 * @return The bytes written, or `-1` with `errno`.
 */
ssize_t prvsly_socket_write(int fd, const void *data, size_t length);

/**
 * @brief `ioctl()`: `FIONBIO`, which changes nothing as no socket waits,
 *        and `FIONREAD`, the bytes that can be read.
 * @param fd The socket; a file fails with `ENOTTY`, a closed socket with
 *        `EBADF`.
 * @param request `FIONBIO` or `FIONREAD`; others are refused with `EINVAL`.
 *        `FIONREAD` takes an `int *` after it, where the bytes go; `NULL`
 *        fails with `EINVAL`.
 * @return `0`, or `-1` with `errno`.
 */
int prvsly_socket_ioctl(int fd, unsigned long request, ...);

/**
 * @brief `fcntl()`: `F_GETFL` says a socket never waits, and the rest
 *        changes nothing; a file goes to the C library.
 * @param fd The descriptor: a socket from `PRVSLY_SOCKET_FIRST` up, a file
 *        below; a closed socket fails with `EBADF`.
 * @param command The command, with an `int` after it.
 * @return For a socket, `F_GETFL`'s flags, `O_RDWR | O_NONBLOCK`, and `0`
 *         for any other command; for a file, what the C library gives; or
 *         `-1` with `errno`.
 */
int prvsly_socket_fcntl(int fd, int command, ...);

/**
 * @brief `gethostname()`: the name the machine has on the network
 *        (`prvsly_network_name` in `host/networking.h`).
 * @param name Where it goes, cut to fit, with its NUL.
 * @param length The bytes @p name holds.
 * @return `0`, or `-1` with `errno` `EINVAL` for no room, a @p length of
 *         `0` or a `NULL` @p name.
 */
int prvsly_socket_gethostname(char *name, size_t length);

/**
 * @brief `getaddrinfo()`: no name is looked up here. SLiRP asks for its own
 *        address this way and does without it.
 * @param node Not looked at.
 * @param service Not looked at.
 * @param hints Not looked at.
 * @param result Not written.
 * @return `EAI_FAIL`.
 */
int prvsly_socket_getaddrinfo(const char *node, const char *service, const struct addrinfo *hints,
                              struct addrinfo **result);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_CALLS_H_ */
