//
// host_network_test.cpp
//
// Tests the desktop simulator's network (boards/desktop/network/
// host_network.hpp) on the host's loopback: a TCP connection made, data
// sent both ways without waiting, nothing there when nothing came, the
// peer's end seen as broken; a datagram sent and received with its
// sender; the first name server of a resolv.conf; and work done on a
// thread of its own.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/desktop/network/host_network.hpp"
#include "core/testing/check.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

namespace {

using prvsly::test::Check;
namespace desktop = prvsly::desktop;

constexpr const char *kName = "desktop network";
constexpr const char *kLoopback = "127.0.0.1";

/** @brief A socket of the test's, bound to the loopback on a port the host picks. */
struct Bound {
  int socket = -1;    ///< The socket.
  unsigned port = 0;  ///< Its port.
};

/**
 * @brief Binds a socket to the loopback.
 * @param type SOCK_STREAM, which then listens, or SOCK_DGRAM.
 * @return It, or one below 0 if it can't.
 */
Bound BindLoopback(int type) {
  Bound bound{.socket = socket(AF_INET, type, 0)};
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t length = sizeof address;
  // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): the BSD socket API takes an IPv4 address as a sockaddr
  if (bound.socket < 0 || bind(bound.socket, reinterpret_cast<sockaddr *>(&address), sizeof address) != 0 ||
      (type == SOCK_STREAM && listen(bound.socket, 1) != 0) ||
      getsockname(bound.socket, reinterpret_cast<sockaddr *>(&address), &length) != 0) {
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    desktop::CloseSocket(bound.socket);
    return {};
  }
  bound.port = ntohs(address.sin_port);
  return bound;
}

/**
 * @brief Waits a moment for the loopback to deliver.
 */
void Settle() { std::this_thread::sleep_for(std::chrono::milliseconds{50}); }

void TestTcp() {
  const Bound listener = BindLoopback(SOCK_STREAM);
  const std::string port = std::to_string(listener.port);
  const int connection = desktop::TcpConnect(kLoopback, port.c_str());
  const int peer = accept(listener.socket, nullptr, nullptr);
  Check(listener.socket >= 0 && connection >= 0 && peer >= 0, kName, "a TCP connection is made");
  std::array<std::byte, 16> buffer{};
  Check(desktop::TcpReceive(connection, buffer) == 0, kName, "nothing there when nothing came");
  Check(desktop::TcpReceive(connection, {}) == 0, kName, "nothing asked for is nothing received, as on the Pi");
#ifdef SO_NOSIGPIPE
  int no_signal = 0;
  socklen_t no_signal_size = sizeof no_signal;
  Check(getsockopt(peer, SOL_SOCKET, SO_NOSIGPIPE, &no_signal, &no_signal_size) == 0 && no_signal == 0, kName, "an accepted socket can still stop the program");
  desktop::PreventSigpipe(peer);
  Check(getsockopt(peer, SOL_SOCKET, SO_NOSIGPIPE, &no_signal, &no_signal_size) == 0 && no_signal != 0, kName, "a send to a closed peer does not stop the program once it is prevented");
#else
  desktop::PreventSigpipe(peer);
#endif
  const std::array<std::byte, 3> hello{std::byte{'h'}, std::byte{'i'}, std::byte{'!'}};
  Check(desktop::TcpSend(connection, hello) == 3, kName, "data is sent without waiting");
  Settle();
  Check(recv(peer, buffer.data(), buffer.size(), 0) == 3 && buffer.at(2) == std::byte{'!'}, kName, "and arrives");
  Check(send(peer, hello.data(), 2, 0) == 2, kName, "the peer answers");
  Settle();
  Check(desktop::TcpReceive(connection, buffer) == 2, kName, "and the answer is received");
  desktop::CloseSocket(peer);
  Settle();
  Check(desktop::TcpReceive(connection, buffer) == desktop::kBroken, kName, "the peer's end is seen as broken");
  Check(desktop::TcpSend(connection, {}) == 0, kName, "nothing to send is nothing sent");
  desktop::CloseSocket(connection);
  desktop::CloseSocket(listener.socket);
  Check(desktop::TcpConnect("no-such-host.invalid", "80") == desktop::kNoSuchHost, kName, "no such host");
  // A port nothing listens on any more: the connection is refused.
  const Bound gone = BindLoopback(SOCK_STREAM);
  desktop::CloseSocket(gone.socket);
  Check(desktop::TcpConnect(kLoopback, std::to_string(gone.port).c_str()) == desktop::kCannotConnect, kName,
        "a port nothing listens on refuses");
}

void TestUdp() {
  const Bound receiver = BindLoopback(SOCK_DGRAM);
  const int sender = desktop::UdpOpen();
  const std::array<std::byte, 4> datagram{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
  const desktop::UdpAddress to{.ip = htonl(INADDR_LOOPBACK), .port = receiver.port};
  Check(sender >= 0 && desktop::UdpSend(sender, to, datagram) == 4, kName, "a datagram is sent");
  Settle();
  std::array<std::byte, 16> buffer{};
  desktop::UdpAddress from{};
  Check(desktop::UdpReceive(receiver.socket, buffer, from) == 4 && from.ip == htonl(INADDR_LOOPBACK) && from.port != 0,
        kName, "and received, with its sender");
  Check(desktop::UdpReceive(receiver.socket, buffer, from) == 0, kName, "and then nothing more");
  Check(desktop::UdpSend(sender, to, {}) == 0, kName, "an empty datagram is not sent");
  desktop::CloseSocket(sender);
  desktop::CloseSocket(receiver.socket);
}

void TestNameServer() {
  in_addr expected{};
  (void)inet_pton(AF_INET, "10.0.0.1", &expected);
  Check(desktop::NameServerIn("# made by hand\nsearch local\nnameserver 10.0.0.1\nnameserver 8.8.8.8\n") == expected.s_addr,
        kName, "the first name server");
  Check(desktop::NameServerIn("  nameserver\t10.0.0.1  \r\n") == expected.s_addr, kName, "with blanks around it");
  Check(!desktop::NameServerIn("nameservers 10.0.0.1\n   \nnameserver fe80::1\n"), kName,
        "none from another word, a blank line or an IPv6 address");
  std::ifstream resolv_conf("/etc/resolv.conf");
  const std::string text{std::istreambuf_iterator<char>(resolv_conf), std::istreambuf_iterator<char>()};
  Check(desktop::HostNameServer() == desktop::NameServerIn(text), kName, "the host's is its resolv.conf's first");
}

/** @brief Notes that the background work ran. */
std::atomic<bool> s_Ran{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the background thread's one way back

void TestBackground() {
  const bool started = desktop::RunInBackground([](void *ran) { static_cast<std::atomic<bool> *>(ran)->store(true); }, &s_Ran);
  for (int wait = 0; wait < 100 && !s_Ran.load(); ++wait) {
    Settle();
  }
  Check(started && s_Ran.load(), kName, "work runs on a thread of its own");
}

}  // namespace

int main() {
  TestTcp();
  TestUdp();
  TestNameServer();
  TestBackground();
  return prvsly::test::Finish();
}
