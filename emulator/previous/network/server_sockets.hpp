/**
 * @file server_sockets.hpp
 * @brief The sockets of Previous's own servers, polled on the emulator's
 *        thread.
 *
 * Previous's servers (portmap, mount, NFS, NetInfo, bootparam and DNS, in
 * `src/slirp/rpc/`) listen on 127.0.0.1, where SLiRP passes them the
 * NeXT's requests, and each of their sockets has a thread of its own that
 * waits (`src/slirp/rpc/csocket.c`, `udpsocket.c` and `tcpsocket.c`). Here
 * nothing waits: `PollServerSockets()` takes what has arrived on each open
 * socket and the connections that wait, and the servers' code runs as it
 * does there (`server_sockets.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_NETWORK_SERVER_SOCKETS_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_NETWORK_SERVER_SOCKETS_HPP_

namespace prvsly {

/**
 * @brief Accepts the connections that wait, and hands each request that
 *        has arrived whole to its server.
 *
 * The network's poll calls it after SLiRP's, which may just have passed the
 * servers requests (`prvsly_next_network_poll` in `slirp_calls.cpp`). Each
 * TCP server accepts at most one connection a call, and each socket is read
 * at most 16 times a call (`kRoundsPerPoll` in `server_sockets.cpp`).
 */
void PollServerSockets();

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_NETWORK_SERVER_SOCKETS_HPP_
