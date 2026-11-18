//
// slirp_test_stubs.c
//
// The stand-ins slirp_expiry_test links SLiRP's slirp.c with, and the calls
// the test drives it through. Both clocks SLiRP could read are the test's:
// the time since the machine started (`prvsly_time()`, `host/clock.h`) and
// the wall clock, which slirp.c reads through `gettimeofday()` and the
// test's build turns into `PrvslyTestGettimeofday()`. SLiRP's socket lists
// hold only the UDP sockets the test opens. Of the rest of SLiRP that
// slirp.c's poll calls, the timers do nothing, and anything else stops the
// test, because the sockets the test opens never reach it.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "slirp.h"

#include "host/clock.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

/// The milliseconds in a second: `1000`.
#define MILLISECONDS_PER_SECOND 1000
/// The microseconds in a millisecond: `1000`.
#define MICROSECONDS_PER_MILLISECOND 1000
/// The UDP sockets the test can have open at once: `4`.
#define TEST_SOCKET_COUNT 4

/// SLiRP's TCP sockets, which `tcp_input.c` defines: always an empty list
/// here, which the test's reset leaves.
struct socket tcb;
/// SLiRP's UDP sockets, which `udp.c` defines: the sockets the test opened
/// and SLiRP has not closed yet; an empty list after the test's reset.
struct socket udb;
/// SLiRP's queue of IP fragments, which `ip_input.c` defines: always empty
/// here, which the test's reset leaves.
struct ipq ipq;
/// The packets SLiRP has queued for the NeXT, which `if.c` defines: always
/// `0` here, so slirp.c's poll never starts sending.
int if_queued = 0;
/// SLiRP's clock in milliseconds, which `misc.c` defines and slirp.c's
/// `updtime()` sets on each poll; `0` until the first poll.
u_int curtime = 0;
/// When SLiRP asked for TCP's fast timer, which `misc.c` defines: `0`, for
/// never, as there are no TCP sockets here.
u_int time_fasttimo = 0;
/// When SLiRP's slow timers last ran, which `misc.c` defines; `0` after the
/// test's reset.
u_int last_slowtimo = 0;

/// The time since the machine started, in milliseconds, which
/// `prvsly_time()` gives in seconds; `0` until the test sets it.
static uint64_t s_uptime_ms = 0;
/// The wall clock, in milliseconds since 1970, which
/// `PrvslyTestGettimeofday()` gives; `0` until the test sets it.
static int64_t s_wall_ms = 0;
/// The test's UDP sockets, each in `udb` from its opening until SLiRP closes
/// it.
static struct socket s_sockets[TEST_SOCKET_COUNT];
/// Whether each of `s_sockets` is open, `1`, or closed, `0`; all `0` after
/// the test's reset.
static int s_socket_open[TEST_SOCKET_COUNT];

/**
 * @brief Stops the test because slirp.c's poll reached a part of SLiRP the
 *        test leaves out.
 * @param name The part's name, for the message.
 */
static void Unreachable(const char *name)
{
	fprintf(stderr, "slirp expiry: slirp.c called %s, which the test leaves out\n", name);
	abort();
}

/**
 * @brief The time since the machine started, as the test set it.
 * @return Seconds, `s_uptime_ms` divided by `MILLISECONDS_PER_SECOND`.
 */
double prvsly_time(void)
{
	return (double)s_uptime_ms / MILLISECONDS_PER_SECOND;
}

/**
 * @brief slirp.c's `gettimeofday()`: the wall clock, as the test set it.
 * @param time Where the time goes, in seconds and microseconds since 1970.
 * @param zone Not looked at.
 * @return `0`, as the call succeeds.
 */
int PrvslyTestGettimeofday(struct timeval *time, void *zone)
{
	(void)zone;
	time->tv_sec = (time_t)(s_wall_ms / MILLISECONDS_PER_SECOND);
	time->tv_usec = (suseconds_t)((s_wall_ms % MILLISECONDS_PER_SECOND) * MICROSECONDS_PER_MILLISECOND);
	return 0;
}

/**
 * @brief Closes one of the test's UDP sockets, as SLiRP does once it
 *        expired: takes it out of `udb` and marks it closed.
 * @param so The socket, one of `s_sockets`.
 */
void udp_detach(struct socket *so)
{
	so->so_prev->so_next = so->so_next;
	so->so_next->so_prev = so->so_prev;
	so->so_next = NULL;
	so->so_prev = NULL;
	s_socket_open[so - s_sockets] = 0;
}

/** @brief TCP's fast timer: does nothing, as there is no TCP connection. */
void tcp_fasttimo(void)
{
}

/** @brief TCP's slow timer: does nothing, as there is no TCP connection. */
void tcp_slowtimo(void)
{
}

/** @brief IP's slow timer: does nothing, as there is no fragment to drop. */
void ip_slowtimo(void)
{
}

/** @brief Not reached: there are no TCP sockets. @param so Not looked at. */
void sorecvoob(struct socket *so)
{
	(void)so;
	Unreachable("sorecvoob");
}

/** @brief Not reached: there are no TCP sockets. @param so Not looked at. */
void tcp_connect(struct socket *so)
{
	(void)so;
	Unreachable("tcp_connect");
}

/**
 * @brief Not reached: there are no TCP sockets.
 * @param so Not looked at.
 * @return Nothing, as it stops the test.
 */
int soread(struct socket *so)
{
	(void)so;
	Unreachable("soread");
	return 0;
}

/**
 * @brief Not reached: there are no TCP sockets.
 * @param tp Not looked at.
 * @return Nothing, as it stops the test.
 */
int tcp_output(struct tcpcb *tp)
{
	(void)tp;
	Unreachable("tcp_output");
	return 0;
}

/**
 * @brief Not reached: there are no TCP sockets.
 * @param m Not looked at.
 * @param iphlen Not looked at.
 * @param inso Not looked at.
 */
void tcp_input(struct mbuf *m, int iphlen, struct socket *inso)
{
	(void)m;
	(void)iphlen;
	(void)inso;
	Unreachable("tcp_input");
}

/**
 * @brief Not reached: there are no TCP sockets.
 * @param so Not looked at.
 * @return Nothing, as it stops the test.
 */
int sowrite(struct socket *so)
{
	(void)so;
	Unreachable("sowrite");
	return 0;
}

/**
 * @brief Not reached: the test's UDP sockets have no descriptor.
 * @param so Not looked at.
 */
void sorecvfrom(struct socket *so)
{
	(void)so;
	Unreachable("sorecvfrom");
}

/** @brief Not reached: `if_queued` is always `0`. */
void if_start(void)
{
	Unreachable("if_start");
}

/**
 * @brief Not reached: there are no TCP sockets to send on.
 * @param fd Not looked at.
 * @param data Not looked at.
 * @param length Not looked at.
 * @param flags Not looked at.
 * @return Nothing, as it stops the test.
 */
ssize_t prvsly_socket_send(int fd, const void *data, size_t length, int flags)
{
	(void)fd;
	(void)data;
	(void)length;
	(void)flags;
	Unreachable("prvsly_socket_send");
	return -1;
}

/**
 * @brief Sets both clocks and runs SLiRP for a moment, as the network's poll
 *        does (`prvsly_next_network_poll()` in
 *        `emulator/previous/network/slirp_calls.cpp`).
 *
 * First `slirp_select_poll()`, which reads the clock, then the next round's
 * `slirp_select_fill()`, which closes each UDP socket that has expired by
 * that time.
 *
 * @param uptime_ms The time since the machine started, in milliseconds, a
 *        whole number of seconds so `prvsly_time()` gives it exactly.
 * @param wall_ms The wall clock, in milliseconds since 1970.
 */
void prvsly_test_slirp_tick(uint64_t uptime_ms, int64_t wall_ms)
{
	s_uptime_ms = uptime_ms;
	s_wall_ms = wall_ms;
	fd_set readable;
	fd_set writable;
	fd_set errors;
	FD_ZERO(&readable);
	FD_ZERO(&writable);
	FD_ZERO(&errors);
	slirp_select_poll(&readable, &writable, &errors);
	int count = -1;
	slirp_select_fill(&count, &readable, &writable, &errors);
}

/**
 * @brief Starts SLiRP with no sockets at the given time: empty lists, the
 *        link up as `slirp_init()` leaves it, and one tick at that time.
 * @param uptime_ms The time since the machine started, as for
 *        `prvsly_test_slirp_tick()`.
 * @param wall_ms The wall clock, in milliseconds since 1970.
 */
void prvsly_test_slirp_reset(uint64_t uptime_ms, int64_t wall_ms)
{
	tcb.so_next = tcb.so_prev = &tcb;
	udb.so_next = udb.so_prev = &udb;
	ipq.ip_link.next = ipq.ip_link.prev = &ipq.ip_link;
	link_up = 1;
	time_fasttimo = 0;
	last_slowtimo = 0;
	for (int index = 0; index < TEST_SOCKET_COUNT; index++)
		s_socket_open[index] = 0;
	prvsly_test_slirp_tick(uptime_ms, wall_ms);
}

/**
 * @brief Opens a UDP socket that expires `SO_EXPIRE` after SLiRP's clock,
 *        as `udp_attach()` (`udp.c`) sets it for a socket SLiRP opens.
 * @return The socket's number, from `0` to `TEST_SOCKET_COUNT` less one;
 *         `-1` if all are open.
 */
int prvsly_test_slirp_open_udp(void)
{
	for (int index = 0; index < TEST_SOCKET_COUNT; index++) {
		if (s_socket_open[index])
			continue;
		struct socket *so = &s_sockets[index];
		memset(so, 0, sizeof(*so));
		so->s = -1;
		so->so_type = IPPROTO_UDP;
		so->so_expire = curtime + SO_EXPIRE;
		so->so_next = udb.so_next;
		so->so_prev = &udb;
		udb.so_next->so_prev = so;
		udb.so_next = so;
		s_socket_open[index] = 1;
		return index;
	}
	return -1;
}

/**
 * @brief How long a UDP socket lives after its last use, SLiRP's
 *        `SO_EXPIRE` (`slirp/socket.h`).
 * @return Milliseconds, `240000`.
 */
unsigned prvsly_test_slirp_expiry_ms(void)
{
	return SO_EXPIRE;
}

/**
 * @brief Whether one of the test's UDP sockets is still open.
 * @param index The socket's number, as `prvsly_test_slirp_open_udp()` gave
 *        it.
 * @return `1` while it is open, `0` once SLiRP has closed it.
 */
int prvsly_test_slirp_udp_is_open(int index)
{
	return s_socket_open[index];
}
