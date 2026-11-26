/**
 * @file no_outside_network.cpp
 * @brief The machine's network for host tests whose connections all stay on 127.0.0.1. The socket table reaches the machine's network through these calls, and none of them is ever made.
 *
 * `emulator/previous/network/terminal_link_test.cpp` and
 * `interface/admin-terminal/terminal_routes_test.cpp` link it with the socket
 * table. A test that needs the machine's network to answer brings its own, as
 * `emulator/previous/sockets/sockets_test.cpp` does.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/networking.h"
#include "host/system.h"

#include <cstdint>

extern "C" {

/** @brief The machine's name. @return `"next5.local"`, the name of a test Pi. */
const char *prvsly_network_name() { return "next5.local"; }

/** @brief Connects to a host outside. @return `-1`, because no host outside answers. */
int prvsly_tcp_connect(const char * /*host*/, const char * /*port*/) { return -1; }

/** @brief Reads from a connection outside. @return `-1`, because there is none. */
int prvsly_tcp_recv(int /*connection*/, void * /*buffer*/, unsigned /*size*/) { return -1; }

/** @brief Writes to a connection outside. @return `-1`, because there is none. */
int prvsly_tcp_send(int /*connection*/, const void * /*buffer*/, unsigned /*size*/) { return -1; }

/** @brief Ends the sending half of a connection outside. There is none, so nothing happens. */
void prvsly_tcp_shutdown(int /*connection*/) {}

/** @brief Closes a connection outside. There is none, so nothing happens. */
void prvsly_tcp_close(int /*connection*/) {}

/** @brief Opens a UDP socket outside. @return `-1`, because none opens. */
int prvsly_udp_open() { return -1; }

/** @brief Sends a datagram outside. @return `-1`, because there is no socket. */
int prvsly_udp_send(int /*handle*/, uint32_t /*ip*/, unsigned /*port*/, const void * /*data*/, unsigned /*size*/) { return -1; }

/** @brief Receives a datagram from outside. @return `-1`, because there is no socket. */
int prvsly_udp_recv(int /*handle*/, void * /*buffer*/, unsigned /*size*/, uint32_t * /*ip*/, unsigned * /*port*/) { return -1; }

/** @brief Closes a UDP socket outside. There is none, so nothing happens. */
void prvsly_udp_close(int /*handle*/) {}

/** @brief Runs a function in the background. @return `0`. The function never runs, because no connection outside is ever made. */
int prvsly_run_in_background(void (* /*function*/)(void *argument), void * /*argument*/) { return 0; }

}  // extern "C"
