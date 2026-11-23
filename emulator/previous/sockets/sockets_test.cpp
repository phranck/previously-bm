//
// sockets_test.cpp
//
// Tests the NeXT network's sockets (emulator/previous/sockets/) through
// BSD's calls, on a network of the test's own: 192.0.2.1 is a server out
// there whose TCP answers in capitals and whose UDP answers on port 53,
// and the background runs when the test says so. A ring of bytes wraps
// and fills; datagrams to 127.0.0.1 reach the socket bound to their port;
// a TCP connection on 127.0.0.1 carries both ways and ends; a connection
// out is made in the background, then carries, ends its sending and still
// reads the answer, and ends, or is refused, or
// finds no such host; one closed while connecting is freed once done; a
// datagram out goes and its answer comes; files still reach the C library;
// and the name is the machine's. And at their limits: a descriptor that is
// no socket, an address that is none, a full table, queue or backlog, one
// end's shutdown, a connection that breaks, and a machine without a
// background, a UDP socket or a datagram's way out.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "emulator/previous/sockets/byte_ring.hpp"
#include "emulator/previous/sockets/socket_calls.h"
#include "emulator/previous/sockets/socket_table.hpp"
#include "host/networking.h"
#include "host/system.h"

#include <sys/socket.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::test::Check;

constexpr const char *kServer = "192.0.2.1";      ///< The server out there.
constexpr const char *kNoHost = "192.0.2.99";     ///< An address with no host.
constexpr std::uint16_t kEchoPort = 7;            ///< The server's TCP port, which answers in capitals.
constexpr std::uint16_t kNamePort = 53;           ///< Its UDP port.
constexpr std::uint16_t kNobodyPort = 9;          ///< A port nobody listens on.
constexpr int kServerConnection = 5;              ///< The machine's connection to the server.
constexpr int kServerSocket = 3;                  ///< The machine's UDP socket.
constexpr std::uint16_t kFirstEphemeral = 49152;  ///< Where ports chosen here start.
constexpr int kNoSocket = -1;                     ///< A descriptor that is no socket here.

/** @brief The test's network, as host/networking.h and host/system.h see it. */
struct Network {
  std::string inbox;                       ///< What the server sends back.
  bool server_closed = false;              ///< Whether the server has ended the connection.
  bool connection_closed = false;          ///< Whether the machine's connection was closed.
  bool connection_shut = false;            ///< Whether the machine's connection ended its sending.
  std::vector<std::uint8_t> sent_datagram; ///< The last datagram out.
  std::uint16_t sent_port = 0;             ///< Its port.
  std::string answer;                      ///< A datagram waiting to come back.
  void (*job)(void *) = nullptr;           ///< A background job waiting to run.
  void *job_argument = nullptr;            ///< What it gets.
  bool background_refused = false;         ///< Whether no background job can be started.
  bool connection_broken = false;          ///< Whether sending on the connection fails.
  bool udp_unavailable = false;            ///< Whether the machine has no UDP socket to give.
  bool udp_broken = false;                 ///< Whether sending a datagram fails.
};

Network s_Network;  ///< The test's network.

/** @brief Runs the background job that waits, as the machine would while the emulator waits. */
void RunBackground() {
  if (s_Network.job != nullptr) {
    void (*job)(void *) = s_Network.job;
    s_Network.job = nullptr;
    job(s_Network.job_argument);
  }
}

/**
 * @brief An AF_INET address.
 * @param ip The address, as text.
 * @param port The port.
 * @return The sockaddr_in.
 */
sockaddr_in Address(const char *ip, std::uint16_t port) {
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = inet_addr(ip);
  address.sin_port = htons(port);
  return address;
}

/**
 * @brief The address as a sockaddr, for the calls.
 * @param address The address.
 * @return It.
 */
const sockaddr *Generic(const sockaddr_in &address) {
  return reinterpret_cast<const sockaddr *>(&address);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): BSD's calls take it so
}

/**
 * @brief A socket's own port.
 * @param fd The socket.
 * @return The port, host byte order.
 */
std::uint16_t OwnPort(int fd) {
  sockaddr_in address{};
  socklen_t length = sizeof address;
  prvsly_socket_getsockname(fd, reinterpret_cast<sockaddr *>(&address), &length);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): as above
  return ntohs(address.sin_port);
}

/**
 * @brief Whether a socket is ready.
 * @param fd The socket.
 * @param for_write For writing rather than reading.
 * @return True if it is.
 */
bool Ready(int fd, bool for_write) {
  prvsly_socket_set set{};
  prvsly_socket_set_put(fd, &set, 1);
  return prvsly_socket_select(fd + 1, for_write ? nullptr : &set, for_write ? &set : nullptr, nullptr, nullptr) > 0;
}

/**
 * @brief Whether a call failed with an error.
 * @param result What it returned.
 * @param error The errno value.
 * @return True if it returned below 0 and errno is @p error.
 */
bool Refused(std::int64_t result, int error) {
  return result < 0 && errno == error;
}

/**
 * @brief Connects a TCP socket.
 * @param fd The socket.
 * @param address Where to.
 * @return What connect() returned.
 */
int Connect(int fd, const sockaddr_in &address) {
  return prvsly_socket_connect(fd, Generic(address), sizeof address);
}

/**
 * @brief What a receive gave, as text.
 * @param buffer The buffer.
 * @param length What the call returned.
 * @return The text; empty for nothing or an error.
 */
std::string Text(const std::array<char, 64> &buffer, ssize_t length) {
  return length > 0 ? std::string(buffer.data(), static_cast<std::size_t>(length)) : std::string{};
}

void TestRing() {
  const char *name = "ring";
  prvsly::ByteRing ring;
  std::vector<std::uint8_t> in(prvsly::ByteRing::kCapacity - 10, 1);
  std::vector<std::uint8_t> out(prvsly::ByteRing::kCapacity);
  Check(ring.Put(in) == in.size() && ring.Take(std::span{out}.first(in.size() - 5)) == in.size() - 5, name,
        "bytes go in and come out");
  const std::vector<std::uint8_t> wrap{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
  Check(ring.Put(wrap) == wrap.size(), name, "past the ring's end, around to its start");
  std::array<std::uint8_t, 25> back{};
  Check(ring.Take(back) == 25 && back.at(5) == 1 && back.at(24) == 20, name, "and out in order");
  Check(ring.Put(std::vector<std::uint8_t>(prvsly::ByteRing::kCapacity + 1, 2)) == prvsly::ByteRing::kCapacity && ring.Full(),
        name, "full, it takes no more");
  ring.Clear();
  Check(ring.Size() == 0 && ring.Take(back) == 0, name, "cleared, it gives nothing");
}

void TestLoopbackUdp() {
  const char *name = "loopback UDP";
  const int one = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  const int two = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  const sockaddr_in any_port = Address("127.0.0.1", 0);
  prvsly_socket_bind(one, Generic(any_port), sizeof any_port);
  prvsly_socket_bind(two, Generic(any_port), sizeof any_port);
  Check(one >= PRVSLY_SOCKET_FIRST && OwnPort(one) >= kFirstEphemeral && OwnPort(one) != OwnPort(two), name,
        "sockets bound to 127.0.0.1 get ports of their own");
  const sockaddr_in to = Address("127.0.0.1", OwnPort(two));
  prvsly_socket_sendto(one, "ping", 4, 0, Generic(to), sizeof to);
  Check(Ready(two, false), name, "a datagram to 127.0.0.1 is there at once");
  std::array<char, 64> buffer{};
  sockaddr_in from{};
  socklen_t from_length = sizeof from;
  const ssize_t got = prvsly_socket_recvfrom(two, buffer.data(), buffer.size(), 0,
                                             reinterpret_cast<sockaddr *>(&from), &from_length);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): as above
  Check(Text(buffer, got) == "ping" && ntohs(from.sin_port) == OwnPort(one), name, "from the sender's port");
  Check(prvsly_socket_recvfrom(two, buffer.data(), buffer.size(), 0, nullptr, nullptr) < 0 && errno == EAGAIN, name,
        "no more: EAGAIN, never waiting");
  prvsly_socket_close(one);
  prvsly_socket_close(two);
}

void TestLoopbackTcp() {
  const char *name = "loopback TCP";
  const int listener = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in any_port = Address("127.0.0.1", 0);
  prvsly_socket_bind(listener, Generic(any_port), sizeof any_port);
  prvsly_socket_listen(listener, 4);
  int client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in to = Address("127.0.0.1", OwnPort(listener));
  Check(prvsly_socket_connect(client, Generic(to), sizeof to) == 0 && Ready(listener, false), name,
        "a connection to a listening socket is there at once");
  const int server = prvsly_socket_accept(listener, nullptr, nullptr);
  Check(server >= PRVSLY_SOCKET_FIRST, name, "and accepted");
  std::array<char, 64> buffer{};
  prvsly_socket_send(client, "hello", 5, 0);
  Check(Text(buffer, prvsly_socket_recv(server, buffer.data(), buffer.size(), 0)) == "hello", name,
        "what one end sends, the other reads");
  prvsly_socket_write(server, "world", 5);
  int available = 0;
  Check(prvsly_socket_ioctl(client, FIONREAD, &available) == 0 && available == 5, name, "FIONREAD says how much");
  Check(Text(buffer, prvsly_socket_recv(client, buffer.data(), buffer.size(), 0)) == "world", name,
        "and the other way, written");
  prvsly_socket_close(client);
  Check(Ready(server, false) && prvsly_socket_recv(server, buffer.data(), buffer.size(), 0) == 0, name,
        "one end closed is the other's end of file");
  client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in nobody = Address("127.0.0.1", kNobodyPort);
  Check(prvsly_socket_connect(client, Generic(nobody), sizeof nobody) < 0 && errno == ECONNREFUSED, name,
        "nobody listening: refused");
  prvsly_socket_close(client);
  prvsly_socket_close(server);
  prvsly_socket_close(listener);
}

void TestOutsideTcp() {
  const char *name = "outside TCP";
  s_Network = Network{};
  int client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in server = Address(kServer, kEchoPort);
  Check(prvsly_socket_connect(client, Generic(server), sizeof server) < 0 && errno == EINPROGRESS && !Ready(client, true),
        name, "a connection out is made in the background");
  RunBackground();
  Check(Ready(client, true) && prvsly_socket_send(client, "", 0, 0) == 0, name,
        "writable once made, and sending nothing works (SLiRP's test)");
  prvsly_socket_send(client, "next", 4, 0);
  std::array<char, 64> buffer{};
  Check(Text(buffer, prvsly_socket_recv(client, buffer.data(), buffer.size(), 0)) == "NEXT", name,
        "data goes out and comes back");
  s_Network.server_closed = true;
  Check(prvsly_socket_recv(client, buffer.data(), buffer.size(), 0) == 0 && s_Network.connection_closed, name,
        "the server's end is the end of file, and the connection is closed");
  Check(prvsly_socket_recv(client, buffer.data(), buffer.size(), 0) == 0, name, "and stays the end");
  prvsly_socket_close(client);
  client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in refused = Address(kServer, kNobodyPort);
  prvsly_socket_connect(client, Generic(refused), sizeof refused);
  RunBackground();
  Check(Ready(client, true) && prvsly_socket_send(client, "", 0, 0) < 0 && errno == ECONNREFUSED, name,
        "refused: writable, and sending fails (SLiRP gives up)");
  prvsly_socket_close(client);
  client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in nowhere = Address(kNoHost, kEchoPort);
  prvsly_socket_connect(client, Generic(nowhere), sizeof nowhere);
  RunBackground();
  Check(Ready(client, true) && prvsly_socket_send(client, "", 0, 0) < 0 && errno == EHOSTUNREACH, name,
        "no such host: unreachable");
  prvsly_socket_close(client);
}

/** @brief `shutdown()` of a connection out ends the machine's sending, and the answer still comes. */
void TestOutsideTcpShutdown() {
  const char *name = "outside TCP shutdown";
  s_Network = Network{};
  const int client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in server = Address(kServer, kEchoPort);
  Connect(client, server);
  RunBackground();
  (void)Ready(client, true);  // select() takes up what the background finished
  prvsly_socket_send(client, "ask", 3, 0);
  Check(prvsly_socket_shutdown(client, SHUT_RD) == 0 && !s_Network.connection_shut, name, "shutdown(SHUT_RD) changes nothing");
  Check(prvsly_socket_shutdown(client, SHUT_WR) == 0 && s_Network.connection_shut, name,
        "shutdown(SHUT_WR) ends the sending of the machine's connection");
  Check(Refused(prvsly_socket_send(client, "x", 1, 0), EPIPE), name, "a send afterwards: EPIPE");
  std::array<char, 64> buffer{};
  Check(Text(buffer, prvsly_socket_recv(client, buffer.data(), buffer.size(), 0)) == "ASK" && !s_Network.connection_closed,
        name, "and the answer still comes");
  s_Network.server_closed = true;
  Check(prvsly_socket_recv(client, buffer.data(), buffer.size(), 0) == 0, name, "until the server's end");
  prvsly_socket_close(client);
}

void TestClosedWhileConnecting() {
  const char *name = "closed while connecting";
  s_Network = Network{};
  const int client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in server = Address(kServer, kEchoPort);
  prvsly_socket_connect(client, Generic(server), sizeof server);
  Check(prvsly_socket_close(client) == 0 && prvsly_socket_send(client, "x", 1, 0) < 0 && errno == EBADF, name,
        "closed, it is gone at once");
  RunBackground();
  (void)Ready(PRVSLY_SOCKET_FIRST, false);  // select() takes up what the background finished
  Check(s_Network.connection_closed, name, "and the connection made meanwhile is closed");
  const int again = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  Check(again == client, name, "its place is free again");
  prvsly_socket_close(again);
}

void TestOutsideUdp() {
  const char *name = "outside UDP";
  s_Network = Network{};
  const int descriptor = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  const sockaddr_in server = Address(kServer, kNamePort);
  Check(prvsly_socket_sendto(descriptor, "dns?", 4, 0, Generic(server), sizeof server) == 4 &&
            s_Network.sent_datagram == std::vector<std::uint8_t>{'d', 'n', 's', '?'} && s_Network.sent_port == kNamePort,
        name, "a datagram out reaches its server");
  s_Network.answer = "dns!";
  std::array<char, 64> buffer{};
  sockaddr_in from{};
  socklen_t from_length = sizeof from;
  const ssize_t got = prvsly_socket_recvfrom(descriptor, buffer.data(), buffer.size(), 0,
                                             reinterpret_cast<sockaddr *>(&from), &from_length);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): as above
  Check(Text(buffer, got) == "dns!" && from.sin_addr.s_addr == inet_addr(kServer) && ntohs(from.sin_port) == kNamePort,
        name, "and its answer comes back, from the server");
  prvsly_socket_close(descriptor);
}

void TestFilesAndOptions() {
  const char *name = "files and options";
  std::array<char, 32> path{"/tmp/prvsly_sockets_XXXXXX"};
  const int file = mkstemp(path.data());
  Check(file >= 0 && prvsly_socket_write(file, "file", 4) == 4, name, "write() on a file still writes it");
  Check(prvsly_socket_fcntl(file, F_GETFL) >= 0 && prvsly_socket_ioctl(file, FIONBIO, nullptr) < 0 && errno == ENOTTY,
        name, "fcntl() on a file is the C library's, and ioctl() is refused");
  Check(prvsly_socket_close(file) == 0, name, "close() on a file still closes it");
  unlink(path.data());
  const int descriptor = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  Check((prvsly_socket_fcntl(descriptor, F_GETFL) & O_NONBLOCK) != 0 && prvsly_socket_ioctl(descriptor, FIONBIO, nullptr) == 0 &&
            prvsly_socket_setsockopt(descriptor, SOL_SOCKET, SO_REUSEADDR, nullptr, 0) == 0,
        name, "a socket never waits, and takes every option");
  prvsly_socket_close(descriptor);
  Check(prvsly_socket(AF_UNIX, SOCK_STREAM, 0) < 0 && errno == EAFNOSUPPORT, name, "a Unix-domain socket is refused");
  std::array<char, 6> host{};
  Check(prvsly_socket_gethostname(host.data(), host.size()) == 0 && std::string_view{host.data()} == "next5", name,
        "the name is the machine's, cut to fit");
}

void TestRefused() {
  const char *name = "refused";
  const int closed = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  prvsly_socket_close(closed);
  const sockaddr_in local = Address("127.0.0.1", 0);
  socklen_t length = sizeof local;
  std::array<char, 64> buffer{};
  Check(Refused(prvsly_socket_bind(kNoSocket, Generic(local), sizeof local), EBADF) &&
            Refused(prvsly_socket_listen(kNoSocket, 1), EBADF) &&
            Refused(prvsly_socket_accept(kNoSocket, nullptr, nullptr), EBADF) && Refused(Connect(kNoSocket, local), EBADF) &&
            Refused(prvsly_socket_sendto(kNoSocket, "x", 1, 0, nullptr, 0), EBADF) &&
            Refused(prvsly_socket_recvfrom(kNoSocket, buffer.data(), buffer.size(), 0, nullptr, nullptr), EBADF) &&
            Refused(prvsly_socket_shutdown(kNoSocket, SHUT_WR), EBADF) &&
            Refused(prvsly_socket_getsockname(kNoSocket, nullptr, &length), EBADF),
        name, "a descriptor that is no socket: EBADF");
  Check(Refused(prvsly_socket_bind(closed, Generic(local), sizeof local), EBADF) &&
            Refused(prvsly_socket_listen(closed, 1), EBADF) && Refused(prvsly_socket_accept(closed, nullptr, nullptr), EBADF) &&
            Refused(Connect(closed, local), EBADF) &&
            Refused(prvsly_socket_recv(closed, buffer.data(), buffer.size(), 0), EBADF) &&
            Refused(prvsly_socket_shutdown(closed, SHUT_WR), EBADF) &&
            Refused(prvsly_socket_getsockname(closed, nullptr, &length), EBADF) && Refused(prvsly_socket_close(closed), EBADF) &&
            Refused(prvsly_socket_ioctl(closed, FIONREAD, nullptr), EBADF) && Refused(prvsly_socket_fcntl(closed, F_GETFL), EBADF) &&
            Refused(prvsly_socket_setsockopt(closed, SOL_SOCKET, SO_REUSEADDR, nullptr, 0), EBADF),
        name, "and a socket closed");

  const int socket = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in unix_family = local;
  unix_family.sin_family = AF_UNIX;
  Check(Refused(prvsly_socket_bind(socket, nullptr, 0), EINVAL) &&
            Refused(prvsly_socket_bind(socket, Generic(unix_family), sizeof unix_family), EINVAL) &&
            Refused(prvsly_socket_connect(socket, Generic(local), sizeof local - 1), EINVAL) &&
            Refused(prvsly_socket_sendto(socket, "x", 1, 0, Generic(unix_family), sizeof unix_family), EINVAL),
        name, "no address, one too short, or one not AF_INET: EINVAL");
  Check(Refused(prvsly_socket_listen(socket, 1), EOPNOTSUPP), name, "a UDP socket doesn't listen");
  Check(Refused(prvsly_socket_send(socket, "x", 1, 0), EDESTADDRREQ), name, "nor sends before it knows where to");
  int available = 0;
  Check(Refused(prvsly_socket_ioctl(socket, FIOASYNC, &available), EINVAL) &&
            Refused(prvsly_socket_ioctl(socket, FIONREAD, nullptr), EINVAL),
        name, "ioctl() but FIONBIO and FIONREAD, or without room for the answer: EINVAL");
  Check(Refused(prvsly_socket_gethostname(nullptr, 0), EINVAL) &&
            prvsly_socket_getaddrinfo("next", nullptr, nullptr, nullptr) == EAI_FAIL,
        name, "no room for the name: EINVAL; and no name is looked up");
  prvsly_socket_close(socket);
}

void TestSets() {
  const char *name = "sets";
  const int one = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  const int two = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  prvsly_socket_set set{};
  prvsly_socket_set_put(one, &set, 1);
  prvsly_socket_set_put(two, &set, 1);
  prvsly_socket_set_put(two, &set, 0);
  prvsly_socket_set_put(two, nullptr, 1);
  prvsly_socket_set_put(kNoSocket, &set, 1);
  Check(prvsly_socket_set_has(one, &set) != 0 && prvsly_socket_set_has(two, &set) == 0 &&
            prvsly_socket_set_has(kNoSocket, &set) == 0 && prvsly_socket_set_has(one, nullptr) == 0,
        name, "a socket put in, one taken out, and nothing for no socket or no set");
  prvsly_socket_set errors{};
  std::ranges::fill(errors.bits, ~0U);
  Check(prvsly_socket_select(two + 1, nullptr, &set, &errors, nullptr) == 1 &&
            std::ranges::all_of(errors.bits, [](std::uint32_t word) { return word == 0; }),
        name, "a UDP socket is writable, and none has an exceptional condition");
  prvsly_socket_close(one);
  prvsly_socket_close(two);
}

void TestLoopbackUdpLimits() {
  const char *name = "loopback UDP limits";
  const int receiver = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  const sockaddr_in any_port = Address("127.0.0.1", 0);
  prvsly_socket_bind(receiver, Generic(any_port), sizeof any_port);
  const sockaddr_in taken = Address("127.0.0.1", OwnPort(receiver));
  const int sender = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  Check(Refused(prvsly_socket_bind(sender, Generic(taken), sizeof taken), EADDRINUSE), name, "a port taken: EADDRINUSE");
  Check(Connect(sender, taken) == 0 && prvsly_socket_send(sender, "one", 3, 0) == 3 &&
            prvsly_socket_sendto(sender, "two", 3, 0, nullptr, 0) == 3 && OwnPort(sender) >= kFirstEphemeral,
        name, "connected, a socket sends where connect() said, from a port of its own");
  int available = 0;
  Check(prvsly_socket_ioctl(receiver, FIONREAD, &available) == 0 && available == 3, name,
        "FIONREAD says the next datagram's bytes");
  for (std::size_t queued = 2; queued < prvsly::SocketTable::kQueuedDatagrams; ++queued) {
    prvsly_socket_send(sender, "more", 4, 0);
  }
  const sockaddr_in nobody = Address("127.0.0.1", kNobodyPort);
  Check(prvsly_socket_send(sender, "lost", 4, 0) == 4 && prvsly_socket_sendto(sender, "x", 1, 0, Generic(nobody), sizeof nobody) == 1,
        name, "a datagram past a full queue, or to a port nobody has, is taken and lost");
  std::array<char, 64> buffer{};
  std::size_t received = 0;
  while (prvsly_socket_recv(receiver, buffer.data(), buffer.size(), 0) > 0) {
    ++received;
  }
  Check(received == prvsly::SocketTable::kQueuedDatagrams && errno == EAGAIN &&
            prvsly_socket_ioctl(receiver, FIONREAD, &available) == 0 && available == 0,
        name, "32 waited, and then nothing");
  prvsly_socket_close(sender);
  prvsly_socket_close(receiver);
}

void TestLoopbackTcpLimits() {
  const char *name = "loopback TCP limits";
  const int listener = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  Check(prvsly_socket_listen(listener, 1) == 0 && OwnPort(listener) >= kFirstEphemeral &&
            Refused(prvsly_socket_accept(listener, nullptr, nullptr), EAGAIN),
        name, "listening without bind(), a socket gets a port; nothing waits: EAGAIN");
  const sockaddr_in to = Address("127.0.0.1", OwnPort(listener));
  std::array<int, prvsly::SocketTable::kWaitingConnections + 1> clients{};
  bool waiting = true;
  for (int &client : clients) {
    client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
    waiting = waiting && (&client == &clients.back() || Connect(client, to) == 0);
  }
  std::array<char, 64> buffer{};
  Check(waiting && Refused(Connect(clients.back(), to), ECONNREFUSED), name, "16 connections wait, the 17th is refused");
  Check(Ready(clients.back(), false) && Ready(clients.back(), true) &&
            Refused(prvsly_socket_recv(clients.back(), buffer.data(), buffer.size(), 0), ECONNREFUSED),
        name, "refused, it is readable and writable, and receiving says so");
  const int asking = clients.front();
  Check(Refused(Connect(asking, to), EISCONN), name, "connected, connecting again: EISCONN");
  const int server = prvsly_socket_accept(listener, nullptr, nullptr);
  prvsly_socket_send(asking, "ask", 3, 0);
  Check(prvsly_socket_shutdown(asking, SHUT_RD) == 0 &&
            Text(buffer, prvsly_socket_recv(server, buffer.data(), buffer.size(), 0)) == "ask" && !Ready(server, false),
        name, "shutdown(SHUT_RD) changes nothing");
  Check(prvsly_socket_shutdown(asking, SHUT_WR) == 0 && Ready(server, false) &&
            prvsly_socket_recv(server, buffer.data(), buffer.size(), 0) == 0,
        name, "shutdown(SHUT_WR): the other end reads to its end");
  Check(Refused(prvsly_socket_send(asking, "x", 1, 0), EPIPE), name, "and the end that shut it sends no more: EPIPE");
  sockaddr_in from{};
  socklen_t from_length = sizeof from;
  Check(Ready(server, true) && prvsly_socket_send(server, "answer", 6, 0) == 6 &&
            Text(buffer, prvsly_socket_recvfrom(asking, buffer.data(), buffer.size(), 0,
                                                reinterpret_cast<sockaddr *>(&from), &from_length)) == "answer" &&  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): as above
            ntohs(from.sin_port) == OwnPort(listener),
        name, "and can still answer, from where it was reached");
  prvsly_socket_close(server);
  Check(Refused(prvsly_socket_send(asking, "x", 1, 0), EPIPE), name, "the other end closed: EPIPE");
  prvsly_socket_close(listener);
  const int left = clients.at(1);
  Check(Ready(left, false) && prvsly_socket_recv(left, buffer.data(), buffer.size(), 0) == 0, name,
        "the listening socket closed: a connection it never took reads its end");
  for (const int client : clients) {
    prvsly_socket_close(client);
  }
  const int unconnected = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  Check(!Ready(unconnected, false) && Refused(prvsly_socket_send(unconnected, "x", 1, 0), ENOTCONN) &&
            Refused(prvsly_socket_recv(unconnected, buffer.data(), buffer.size(), 0), ENOTCONN),
        name, "not connected: not readable, and ENOTCONN either way");
  prvsly_socket_close(unconnected);
}

void TestTable() {
  const char *name = "table";
  s_Network = Network{};
  prvsly::SocketTable table;
  Check(!table.Exists(prvsly::SocketTable::kSockets) && table.Bind(prvsly::SocketTable::kSockets, {}).error == EBADF, name,
        "no socket past the table's end");
  std::size_t opened = 0;
  prvsly::SocketResult result = table.Open(prvsly::SocketKind::kStream);
  for (; result.error == 0; result = table.Open(prvsly::SocketKind::kStream)) {
    ++opened;
  }
  Check(opened == prvsly::SocketTable::kSockets && result.error == EMFILE, name, "256 sockets, then EMFILE");
  prvsly::SocketAddress listening{};
  (void)table.Listen(0);
  (void)table.LocalAddress(0, listening);
  Check(table.Connect(1, {.ip = htonl(INADDR_LOOPBACK), .port = listening.port}).error == EMFILE, name,
        "a connection on 127.0.0.1 with no socket left for its other end: EMFILE");
  // Gone with a connection made and not yet taken up: the table frees its job.
  (void)table.Close(2);
  (void)table.Open(prvsly::SocketKind::kStream);
  Check(table.Connect(2, {.ip = inet_addr(kServer), .port = htons(kEchoPort)}).error == EINPROGRESS, name,
        "a connection out from a table of the test's own");
  RunBackground();
}

void TestOutsideTcpStates() {
  const char *name = "outside TCP states";
  s_Network = Network{};
  const int client = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  const sockaddr_in server = Address(kServer, kEchoPort);
  Connect(client, server);
  std::array<char, 64> buffer{};
  Check(Refused(Connect(client, server), EALREADY) && !Ready(client, false) &&
            Refused(prvsly_socket_send(client, "x", 1, 0), EAGAIN) &&
            Refused(prvsly_socket_recv(client, buffer.data(), buffer.size(), 0), EAGAIN),
        name, "while connecting: EALREADY, not readable, and EAGAIN either way");
  RunBackground();
  (void)Ready(client, true);  // select() takes up what the background finished
  Check(Refused(Connect(client, server), EISCONN) && !Ready(client, false) &&
            Refused(prvsly_socket_recv(client, buffer.data(), buffer.size(), 0), EAGAIN) &&
            prvsly_socket_recv(client, buffer.data(), 0, 0) == 0,
        name, "connected: EISCONN, nothing there yet, and no room takes nothing");
  prvsly_socket_send(client, "next", 4, 0);
  int available = 0;
  Check(Ready(client, false) && prvsly_socket_ioctl(client, FIONREAD, &available) == 0 && available == 4, name,
        "the answer: readable, and FIONREAD says how much");
  Check(Text(buffer, prvsly_socket_recv(client, buffer.data(), 2, 0)) == "NE" &&
            Text(buffer, prvsly_socket_recv(client, buffer.data(), buffer.size(), 0)) == "XT",
        name, "read in parts");
  s_Network.connection_broken = true;
  Check(Refused(prvsly_socket_send(client, "x", 1, 0), EPIPE) && Ready(client, false) &&
            Refused(prvsly_socket_send(client, "x", 1, 0), EPIPE),
        name, "the connection broken: EPIPE, readable, and EPIPE from then on");
  Check(prvsly_socket_close(client) == 0 && s_Network.connection_closed, name, "closed, its connection is closed");

  s_Network = Network{};
  s_Network.background_refused = true;
  const int unreachable = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  Check(Refused(Connect(unreachable, server), ENETUNREACH) && Ready(unreachable, true), name,
        "no background for the connection: ENETUNREACH");
  prvsly_socket_close(unreachable);
}

void TestOutsideUdpFailures() {
  const char *name = "outside UDP failures";
  s_Network = Network{};
  const int descriptor = prvsly_socket(AF_INET, SOCK_DGRAM, 0);
  const sockaddr_in server = Address(kServer, kNamePort);
  s_Network.udp_unavailable = true;
  Check(Refused(prvsly_socket_sendto(descriptor, "dns?", 4, 0, Generic(server), sizeof server), ENETUNREACH), name,
        "no UDP socket on the machine: ENETUNREACH");
  s_Network.udp_unavailable = false;
  s_Network.udp_broken = true;
  Check(Refused(prvsly_socket_sendto(descriptor, "dns?", 4, 0, Generic(server), sizeof server), ENETUNREACH), name,
        "and so when sending fails");
  std::array<char, 64> buffer{};
  Check(!Ready(descriptor, false) && Refused(prvsly_socket_recv(descriptor, buffer.data(), buffer.size(), 0), EAGAIN),
        name, "nothing came: not readable, EAGAIN");
  s_Network.answer = "dns!";
  int available = 0;
  Check(Ready(descriptor, false) && prvsly_socket_ioctl(descriptor, FIONREAD, &available) == 0 && available == 4 &&
            Text(buffer, prvsly_socket_recv(descriptor, buffer.data(), buffer.size(), 0)) == "dns!",
        name, "a datagram came: readable, FIONREAD says its bytes, and it is read");
  prvsly_socket_close(descriptor);
}

}  // namespace

extern "C" {

const char *prvsly_network_name() {
  return "next5.local";
}

int prvsly_tcp_connect(const char *host, const char *port) {
  if (std::string_view{host} != kServer) {
    return -2;
  }
  return std::atoi(port) == kEchoPort ? kServerConnection : -1;
}

int prvsly_tcp_recv(int /*connection*/, void *buffer, unsigned size) {
  if (s_Network.inbox.empty()) {
    return s_Network.server_closed ? -1 : 0;
  }
  const std::size_t count = std::min<std::size_t>(size, s_Network.inbox.size());
  s_Network.inbox.copy(static_cast<char *>(buffer), count);
  s_Network.inbox.erase(0, count);
  return static_cast<int>(count);
}

int prvsly_tcp_send(int /*connection*/, const void *buffer, unsigned size) {
  if (s_Network.connection_broken) {
    return -1;
  }
  const std::string_view sent{static_cast<const char *>(buffer), size};
  for (const char character : sent) {
    s_Network.inbox.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(character))));
  }
  return static_cast<int>(size);
}

void prvsly_tcp_shutdown(int /*connection*/) {
  s_Network.connection_shut = true;
}

void prvsly_tcp_close(int /*connection*/) {
  s_Network.connection_closed = true;
}

int prvsly_udp_open() {
  return s_Network.udp_unavailable ? -1 : kServerSocket;
}

int prvsly_udp_send(int /*handle*/, uint32_t /*ip*/, unsigned port, const void *data, unsigned size) {
  if (s_Network.udp_broken) {
    return -1;
  }
  const auto *bytes = static_cast<const std::uint8_t *>(data);
  s_Network.sent_datagram.assign(bytes, bytes + size);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): the C call's length
  s_Network.sent_port = static_cast<std::uint16_t>(port);
  return static_cast<int>(size);
}

int prvsly_udp_recv(int /*handle*/, void *buffer, unsigned size, uint32_t *ip, unsigned *port) {
  if (s_Network.answer.empty()) {
    return 0;
  }
  const std::size_t count = std::min<std::size_t>(size, s_Network.answer.size());
  s_Network.answer.copy(static_cast<char *>(buffer), count);
  s_Network.answer.clear();
  *ip = inet_addr(kServer);
  *port = kNamePort;
  return static_cast<int>(count);
}

void prvsly_udp_close(int /*handle*/) {}

int prvsly_run_in_background(void (*function)(void *argument), void *argument) {
  if (s_Network.background_refused) {
    return 0;
  }
  s_Network.job = function;
  s_Network.job_argument = argument;
  return 1;
}

}  // extern "C"

int main() {
  TestRing();
  TestLoopbackUdp();
  TestLoopbackTcp();
  TestOutsideTcp();
  TestOutsideTcpShutdown();
  TestClosedWhileConnecting();
  TestOutsideUdp();
  TestFilesAndOptions();
  TestRefused();
  TestSets();
  TestLoopbackUdpLimits();
  TestLoopbackTcpLimits();
  TestTable();
  TestOutsideTcpStates();
  TestOutsideUdpFailures();
  return prvsly::test::Finish();
}
