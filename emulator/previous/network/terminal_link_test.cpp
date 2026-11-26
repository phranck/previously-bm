//
// terminal_link_test.cpp
//
// Tests the admin's Terminal's connection to the NeXT's Telnet
// (emulator/previous/network/terminal_link.hpp) against the socket table
// itself, with a socket of the test's own listening where SLiRP's forward
// does. The link is there only while SLiRP runs; it opens once asked, carries
// both ways, holds a full ring back without dropping a byte, closes when
// asked and drops what waited, and ends when the NeXT ends the connection,
// when SLiRP stops, and when nobody listens.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "emulator/previous/network/terminal_link.hpp"
#include "emulator/previous/sockets/socket_calls.h"
#include "host/networking.h"
#include "host/system.h"

#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;
using prvsly::terminal::LinkState;

constexpr std::size_t kMoreThanARing = 6000;  ///< Bytes the NeXT sends at once in the backpressure test: more than a ring holds.
constexpr std::size_t kReadBytes = 8192;      ///< Room for one read in the test.
constexpr int kPollsMax = 64;                 ///< The polls a transfer gets at most before the test gives up.

/**
 * @brief Opens the stand-in for SLiRP's forward: a socket listening on the forward's port.
 * @return Its descriptor.
 */
int Listen() {
  const int listener = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<std::uint16_t>(prvsly::terminal::kTelnetForwardPort));
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  prvsly_socket_bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof address);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): BSD's calls take it so
  prvsly_socket_listen(listener, 1);
  return listener;
}

/**
 * @brief Reads all that has arrived on the NeXT's side of a connection.
 * @param connection The descriptor.
 * @return The bytes, or `"<end>"` once the connection has ended and nothing is left.
 */
std::string ReadNext(int connection) {
  std::array<char, kReadBytes> buffer{};
  const ssize_t count = prvsly_socket_recv(connection, buffer.data(), buffer.size(), 0);
  if (count == 0) {
    return "<end>";
  }
  return count < 0 ? std::string{} : std::string(buffer.data(), static_cast<std::size_t>(count));
}

/**
 * @brief Takes all the admin's side has from the NeXT.
 * @return The bytes.
 */
std::string ReceiveAll() {
  std::array<char, kReadBytes> buffer{};
  const std::size_t count = prvsly::terminal::ReceiveFromNext(buffer);
  return {buffer.data(), count};
}

/**
 * @brief Opens the link and accepts its connection on the stand-in.
 * @param listener The stand-in.
 * @return The NeXT's side of the connection.
 */
int OpenAndAccept(int listener) {
  static_cast<void>(prvsly::terminal::OpenLink());
  prvsly::terminal::PollTerminalLink(true);
  return prvsly_socket_accept(listener, nullptr, nullptr);
}

/**
 * @brief Closes the link and has the poll answer it.
 */
void CloseAndPoll() {
  prvsly::terminal::CloseLink();
  prvsly::terminal::PollTerminalLink(true);
}

void TestOpenAndCarry(int listener) {
  const char *name = "open and carry";
  Check(!prvsly::terminal::LinkAvailable(), name, "before the network's first poll there is no link to be had");
  prvsly::terminal::PollTerminalLink(true);
  Check(prvsly::terminal::LinkAvailable(), name, "once SLiRP runs there is");
  Check(prvsly::terminal::LinkStateNow() == LinkState::kClosed, name, "and it is closed");
  Check(prvsly::terminal::OpenLink(), name, "a connection is asked for");
  Check(prvsly::terminal::LinkStateNow() == LinkState::kOpening, name, "and is opening until the poll answers");
  Check(!prvsly::terminal::OpenLink(), name, "a second is refused while one is asked for");
  prvsly::terminal::PollTerminalLink(true);
  Check(prvsly::terminal::LinkStateNow() == LinkState::kOpen, name, "the poll connects");
  const int connection = prvsly_socket_accept(listener, nullptr, nullptr);
  Check(connection >= 0, name, "to the forward's port");
  static_cast<void>(prvsly_socket_send(connection, "login: ", std::string_view("login: ").size(), 0));
  prvsly::terminal::PollTerminalLink(true);
  Check(ReceiveAll() == "login: ", name, "what the NeXT sends reaches the admin");
  const std::string_view typed = "me\r";
  Check(prvsly::terminal::SendToNext({typed.data(), typed.size()}) == typed.size(), name, "the admin's bytes are taken");
  prvsly::terminal::PollTerminalLink(true);
  Check(ReadNext(connection) == typed, name, "and reach the NeXT");
  CloseAndPoll();
  Check(prvsly::terminal::LinkStateNow() == LinkState::kClosed, name, "a close is answered at the next poll");
  Check(ReadNext(connection) == "<end>", name, "and the NeXT reads the connection's end");
  prvsly_socket_close(connection);
}

void TestBackpressure(int listener) {
  const char *name = "backpressure";
  const int connection = OpenAndAccept(listener);
  const std::string sent(kMoreThanARing, 'x');
  std::size_t handed = 0;
  for (int poll = 0; poll < kPollsMax; ++poll) {
    if (handed < sent.size()) {
      const ssize_t count = prvsly_socket_send(connection, sent.data() + handed, sent.size() - handed, 0);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): the rest of the bytes
      handed += count > 0 ? static_cast<std::size_t>(count) : 0;
    }
    prvsly::terminal::PollTerminalLink(true);  // nobody reads, so the ring from the NeXT fills
  }
  std::string arrived = ReceiveAll();
  Check(arrived.size() == prvsly::terminal::kTerminalRingBytes, name, "the ring from the NeXT fills, and holds the rest back");
  for (int poll = 0; poll < kPollsMax && arrived.size() < sent.size(); ++poll) {
    if (handed < sent.size()) {
      const ssize_t count = prvsly_socket_send(connection, sent.data() + handed, sent.size() - handed, 0);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): as above
      handed += count > 0 ? static_cast<std::size_t>(count) : 0;
    }
    prvsly::terminal::PollTerminalLink(true);
    arrived += ReceiveAll();
  }
  Check(arrived == sent, name, "and every byte arrives, in order");
  const std::string typed(kMoreThanARing, 'y');
  Check(prvsly::terminal::SendToNext({typed.data(), typed.size()}) == prvsly::terminal::kTerminalRingBytes, name,
        "the ring to the NeXT takes as much as it holds");
  Check(prvsly::terminal::SendToNext({typed.data(), typed.size()}) == 0, name, "and nothing more while it is full");
  CloseAndPoll();
  Check(prvsly::terminal::OpenLink(), name, "after a close the link opens again");
  prvsly::terminal::PollTerminalLink(true);
  const int second = prvsly_socket_accept(listener, nullptr, nullptr);
  prvsly::terminal::PollTerminalLink(true);
  Check(ReadNext(second).empty(), name, "and what waited for the last connection is gone");
  CloseAndPoll();
  prvsly_socket_close(second);
  prvsly_socket_close(connection);
}

void TestEnds(int listener) {
  const char *name = "ends";
  int connection = OpenAndAccept(listener);
  static_cast<void>(prvsly_socket_send(connection, "bye", 3, 0));
  prvsly_socket_close(connection);
  prvsly::terminal::PollTerminalLink(true);
  Check(prvsly::terminal::LinkStateNow() == LinkState::kEnded, name, "the NeXT's end of the connection ends the link");
  Check(ReceiveAll() == "bye", name, "after what the NeXT sent last");
  Check(!prvsly::terminal::OpenLink(), name, "an ended link opens again only once closed");
  CloseAndPoll();
  Check(prvsly::terminal::LinkStateNow() == LinkState::kClosed, name, "and its close is answered");

  connection = OpenAndAccept(listener);
  prvsly::terminal::PollTerminalLink(false);
  Check(!prvsly::terminal::LinkAvailable(), name, "while SLiRP is stopped there is no link to be had");
  Check(prvsly::terminal::LinkStateNow() == LinkState::kEnded, name, "and SLiRP's stop ends the link");
  Check(ReadNext(connection) == "<end>", name, "and its connection");
  prvsly::terminal::CloseLink();
  prvsly::terminal::PollTerminalLink(false);
  Check(prvsly::terminal::LinkStateNow() == LinkState::kClosed, name, "a close is answered while SLiRP is stopped");
  Check(prvsly::terminal::OpenLink(), name, "a connection asked for while SLiRP is stopped");
  prvsly::terminal::PollTerminalLink(false);
  Check(prvsly::terminal::LinkStateNow() == LinkState::kEnded, name, "ends at once");
  prvsly::terminal::CloseLink();
  prvsly::terminal::PollTerminalLink(true);
  prvsly_socket_close(connection);

  prvsly_socket_close(listener);
  Check(prvsly::terminal::OpenLink(), name, "with nobody listening a connection is asked for");
  prvsly::terminal::PollTerminalLink(true);
  Check(prvsly::terminal::LinkStateNow() == LinkState::kEnded, name, "and ends at once");
  CloseAndPoll();
}

}  // namespace

// The socket table reaches the machine's network through these; the test's
// connections all stay on 127.0.0.1, so none of them is ever made.
extern "C" {

const char *prvsly_network_name() { return "next5.local"; }
int prvsly_tcp_connect(const char * /*host*/, const char * /*port*/) { return -1; }
int prvsly_tcp_recv(int /*connection*/, void * /*buffer*/, unsigned /*size*/) { return -1; }
int prvsly_tcp_send(int /*connection*/, const void * /*buffer*/, unsigned /*size*/) { return -1; }
void prvsly_tcp_shutdown(int /*connection*/) {}
void prvsly_tcp_close(int /*connection*/) {}
int prvsly_udp_open() { return -1; }
int prvsly_udp_send(int /*handle*/, uint32_t /*ip*/, unsigned /*port*/, const void * /*data*/, unsigned /*size*/) { return -1; }
int prvsly_udp_recv(int /*handle*/, void * /*buffer*/, unsigned /*size*/, uint32_t * /*ip*/, unsigned * /*port*/) { return -1; }
void prvsly_udp_close(int /*handle*/) {}
int prvsly_run_in_background(void (* /*function*/)(void *argument), void * /*argument*/) { return 0; }

}  // extern "C"

int main() {
  const int listener = Listen();
  TestOpenAndCarry(listener);
  TestBackpressure(listener);
  TestEnds(listener);
  return prvsly::test::Finish();
}
