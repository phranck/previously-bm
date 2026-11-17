/**
 * @file socket_host.hpp
 * @brief Circle's `CSocket` on the host: what the socket tests of `tests/circle/` share.
 *
 * The socket tests, `tests/circle/socket_listen_table_test.cpp` and `tests/circle/socket_send_yield_test.cpp`, run
 * Circle's real `lib/net/socket.cpp` on the transport layer and TCP connections of `tests/circle/tcp_network.hpp`.
 * `socket.cpp` reaches that transport layer and the network's configuration through `CNetSubSystem`, and gives the
 * other tasks a turn through `CScheduler::Yield()`. Circle's own sources of both need the whole network stack and its
 * tasks, so `socket_host.cpp` defines the member functions `socket.cpp` calls in their place, and counts the yields.
 * Both tests link it (`CIRCLE_SOCKET_OBJECTS` in `tests/circle/module.mk`).
 *
 * Only calls that Circle's `develop` branch has are made here, so a test built on this header also builds from the
 * Circle commit before the change it checks (`tests/circle/red_run.py`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_STUBS_SOCKET_HOST_HPP_
#define PRVSLY_TESTS_CIRCLE_STUBS_SOCKET_HOST_HPP_

#include <circle/net/socket.h>
#include <circle/types.h>

#include <memory>

#include "tests/circle/tcp_network.hpp"

namespace prvsly::test::socket_host {

/// The sequence number of the SYN of every client `ClientConnects()` connects: `1000`. Its next segment carries one
/// more.
inline constexpr u32 kClientSequence = 1000;

/**
 * @brief Opens a socket that listens on a port of a network, which every socket of the test uses from now on.
 *
 * Reports through `prvsly::test::Check()` whether the socket listens.
 *
 * @param network The network; the sockets made afterwards use it too, until the next call names another one.
 * @param port The port.
 * @param backlog The entries of the socket's listening table, `1` to `SOCKET_MAX_LISTEN_BACKLOG`.
 * @param name The test's name, for the check.
 * @return The socket, which listens unless the check failed.
 */
std::unique_ptr<CSocket> ListeningSocket(tcp_network::Network &network, u16 port, unsigned backlog, const char *name);

/**
 * @brief Accepts a client, as a server does.
 * @param socket The listening socket.
 * @param client_port Where the accepted client's port goes; `0` there if `Accept()` could not accept one. `nullptr`,
 *        the default, for none.
 * @return The socket for the client; null if `Accept()` could not accept one.
 */
std::unique_ptr<CSocket> AcceptClient(CSocket &socket, u16 *client_port = nullptr);

/**
 * @brief A client sends its SYN, with the sequence number `kClientSequence`, and the ACK of the Pi's SYN/ACK, which
 *        completes its handshake.
 * @param network The network.
 * @param client_port The client's port.
 * @return The acknowledgment number of the client's ACK, one past the sequence number of the Pi's SYN/ACK; `0` where
 *         the Pi did not answer the SYN with one segment.
 */
u32 ClientConnects(tcp_network::Network &network, u16 client_port);

/**
 * @brief How often `CScheduler::Yield()` ran.
 * @return The count since the program started, from `0`; one more for each call.
 */
unsigned Yields();

}  // namespace prvsly::test::socket_host

#endif  // PRVSLY_TESTS_CIRCLE_STUBS_SOCKET_HOST_HPP_
