/**
 * @file slirp_calls.cpp
 * @brief Previous's Ethernet calls on SLiRP, and the network polled from
 *        the front end: see next_network.h.
 *
 * Previous's `enet_slirp.c` runs SLiRP on a thread of its own every
 * 1.23 ms; here `prvsly_next_network_poll()` runs it 200 times a second of
 * the NeXT's time, on the emulator's thread, so nothing needs a lock.
 * Packets SLiRP has for the NeXT wait in a queue, which Previous's Ethernet
 * chip (`ethernet.c`) takes one at a time. SLiRP reads its DNS server from
 * the machine's `/etc/resolv.conf`, which the Pi hasn't: it is the one the
 * network's DHCP gave, once the network is up. Previous's `ethernet.c`
 * calls the `enet_slirp_*` calls here while the NeXT's Ethernet is
 * connected in Previous's settings (`bEthernetConnected`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/network/next_network.h"

#include "core/memory/heap_array.hpp"
#include "core/memory/span_at.hpp"
#include "core/network/clock_set.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/host/prefix.h"
#include "emulator/previous/network/frame_layout.hpp"
#include "emulator/previous/network/frame_summary.hpp"
#include "emulator/previous/network/rip_family.hpp"
#include "emulator/previous/network/server_sockets.hpp"
#include "emulator/previous/sockets/socket_calls.h"
#include "host/log.h"
#include "host/networking.h"

// <sys/socket.h> before <arpa/inet.h>, which names socklen_t on the Pi
// without including it.
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <span>

// Previous's headers here declare C functions without saying so. SLiRP's
// fd_set is the NeXT network's set, as SLiRP is compiled
// (emulator/previous/sockets/socket_redirect.h); slirp.h is left out, as it
// defines min() and max() as macros.
extern "C" {
#include <enet_slirp.h>
#include <ethernet.h>
#include <timing.h>
/** SLiRP's fd_set, as its files are compiled. */
#define fd_set prvsly_socket_set
#include <libslirp.h>
#include <slirpmain.h>
#undef fd_set
#include <rpc/rpc.h>
}

namespace {

/// The longest packet for the NeXT kept: `4096` bytes, as Previous's
/// `queuepacket` holds (`includes/queue.h`). A longer one is dropped without
/// a word; the NeXT's Ethernet frames are at most 1518 bytes
/// (`ENET_FRAMESIZE_MAX` in `ethernet.c`).
constexpr std::size_t kPacketBytes = 4096;
/// The packets that wait for the NeXT's Ethernet at most: `128`; more are
/// dropped, and the log hears it the first time in a run. With
/// `kPacketBytes` they size the queue's 512 KiB, set aside as SLiRP first
/// starts.
constexpr std::size_t kQueuedPackets = 128;
/// SLiRP's routing table goes to the NeXT this often: every `30` seconds of
/// the NeXT's time, as `enet_slirp.c` has it (`SLIRP_RIP_SEC`). The NeXT's
/// `routed` learns its default route from it.
constexpr std::uint64_t kRipSeconds = 30;
/// An IPv4 address's bytes: `4`.
constexpr std::size_t kIpAddressBytes = 4;
/// The digits of a byte in hexadecimal: `2`, as the log writes the NeXT's
/// Ethernet address.
constexpr unsigned kHexDigits = 2;

/** @brief One of the machine's ports forwarded to the NeXT's, as `enet_slirp.c` has them. */
struct Forward {
  int machine_port = 0;  ///< The machine's port, `42320` to `42380` in `kForwards`; `0` by default.
  int next_port = 0;     ///< The NeXT's, `20` to `80` in `kForwards`; `0` by default.
};

/// The frames each way the log names after each start of SLiRP: `32`. They
/// cover a start of NeXTSTEP's network from its BOOTP request to NetInfo's
/// first requests, so a start that stops on its network shows which side
/// stopped sending. Later frames go unnamed, so a busy network cannot fill
/// the log.
constexpr unsigned kLoggedFrames = 32;

/// The ports forwarded, set up once as SLiRP first starts: `42320` and
/// `42321` to FTP data and control, `20` and `21`, `42322` to SSH, `22`,
/// `42323` to Telnet, `23`, and `42380` to HTTP, `80`. No use on the Pi,
/// which has no way in, but harmless.
constexpr std::array kForwards{Forward{.machine_port = 42320, .next_port = 20}, Forward{.machine_port = 42321, .next_port = 21},
                               Forward{.machine_port = 42322, .next_port = 22}, Forward{.machine_port = 42323, .next_port = 23},
                               Forward{.machine_port = 42380, .next_port = 80}};

/** @brief The NeXT's network; only the emulator's thread touches it. */
struct NextNetwork {
  /// Whether SLiRP is set up, which happens once a run; `false` at the
  /// start.
  bool initialized = false;
  /// Whether it runs: `true` from `enet_slirp_start()`, `false` at the start
  /// and after `enet_slirp_stop()`. While `false`, nothing goes either way
  /// and the poll does nothing.
  bool started = false;
  /// When the routing table goes next, in Previous's seconds
  /// (`Timing_GetSaveTime`); `0` at the start and after each start, which
  /// the next poll sets to `kRipSeconds` from then.
  std::uint64_t rip_due = 0;
  /// The frames from the NeXT since SLiRP started, counting on past
  /// `0xFFFFFFFF` from `0`; `0` at the start and after each start. The log
  /// names the first `kLoggedFrames`.
  std::uint32_t frames_from = 0;
  /// The frames to the NeXT its Ethernet chip took from the queue since then,
  /// likewise.
  std::uint32_t frames_to = 0;
  /// The frames for the NeXT dropped since then because the queue was full,
  /// likewise.
  std::uint32_t dropped = 0;
  /// Whether the log heard the queue was full, once a run; `false` at the
  /// start.
  bool told_full = false;
  /// The queue's packets, `kQueuedPackets` of `kPacketBytes` each; empty
  /// until SLiRP first starts, and while it is empty nothing is queued.
  prvsly::HeapArray<std::uint8_t> packets;
  /// Their lengths, each from `1` to `kPacketBytes`.
  std::array<std::size_t, kQueuedPackets> lengths{};
  /// The oldest packet, from `0` to `kQueuedPackets` less one; `0` at the
  /// start, after a start and after a stop.
  std::size_t first = 0;
  /// How many wait, from `0` to `kQueuedPackets`; `0` at the start, after a
  /// start and after a stop.
  std::size_t count = 0;
};

/// The NeXT's network.
NextNetwork s_Network;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one network, see above

/**
 * @brief A packet's room in the queue.
 * @param slot Its slot, from `0` to `kQueuedPackets` less one.
 * @return The room, `kPacketBytes`.
 */
std::span<std::uint8_t> PacketRoom(std::size_t slot) {
  return s_Network.packets.Span().subspan(slot * kPacketBytes, kPacketBytes);
}

/**
 * @brief Logs a frame one way if it is one of the first `kLoggedFrames` that
 *        way since SLiRP started, as `"network: frame 3 from the NeXT, 342
 *        bytes, broadcast, UDP 68 to 67"` (`prvsly::Describe()`).
 * @param number The frame's number that way since SLiRP started, from `1`;
 *        above `kLoggedFrames` nothing is logged. A count that passes
 *        `0xFFFFFFFF` starts again from `0`, so the log names frames `0` to
 *        `kLoggedFrames` again.
 * @param way `"from"` or `"to"`.
 * @param frame The frame.
 */
void LogFrame(std::uint32_t number, const char *way, std::span<const std::uint8_t> frame) {
  if (number > kLoggedFrames) {
    return;
  }
  prvsly::TextLine line;
  line << "network: frame " << number << ' ' << way << " the NeXT, " << frame.size() << " bytes, ";
  prvsly::Describe(line, prvsly::SummaryOf(frame));
  prvsly_log(line.CString());
}

/**
 * @brief Takes the DNS server the network's DHCP gave, once the network is
 *        up.
 *
 * Only while SLiRP's `dns_addr` is `0` or the loopback: once it has a
 * server, from the machine's `/etc/resolv.conf` or from here, it keeps it.
 * The log hears the server taken, after `"network: DNS "`.
 */
void TakeDnsServer() {
  if (dns_addr.s_addr != 0 && dns_addr.s_addr != loopback_addr.s_addr) {
    return;
  }
  std::uint32_t ip = 0;
  if (prvsly_dns_server(&ip) == 0) {
    return;
  }
  dns_addr.s_addr = ip;
  const auto bytes = std::bit_cast<std::array<std::uint8_t, kIpAddressBytes>>(ip);
  prvsly::TextLine line;
  line << "network: DNS " << std::get<0>(bytes) << '.' << std::get<1>(bytes) << '.' << std::get<2>(bytes) << '.'
       << std::get<3>(bytes);
  prvsly_log(line.CString());
}

}  // namespace

extern "C" {

/**
 * @brief Whether SLiRP may send the NeXT packets.
 * @return `1` while it runs, `0` while it doesn't.
 */
int slirp_can_output() {
  return s_Network.started ? 1 : 0;
}

/**
 * @brief A packet for the NeXT, from SLiRP: it waits for the Ethernet chip.
 *
 * A RIP packet gets RIP's family for IP on the way (`prvsly::FixRipFamily`).
 * With `kQueuedPackets` waiting it is dropped and counted
 * (`prvsly_next_network_read()`).
 *
 * @param pkt The Ethernet frame; `NULL` is dropped.
 * @param pkt_len Its bytes, from `1` to `kPacketBytes`; any other length is
 *        dropped.
 */
void slirp_output(const uint8_t *pkt, int pkt_len) {
  if (pkt == nullptr || pkt_len <= 0 || static_cast<std::size_t>(pkt_len) > kPacketBytes || s_Network.packets.Empty()) {
    return;
  }
  if (s_Network.count == kQueuedPackets) {
    ++s_Network.dropped;
    if (!s_Network.told_full) {
      prvsly_log("network: the NeXT takes packets slower than they come, some are dropped");
      s_Network.told_full = true;
    }
    return;
  }
  const std::size_t slot = (s_Network.first + s_Network.count) % kQueuedPackets;
  const auto length = static_cast<std::size_t>(pkt_len);
  const std::span<std::uint8_t> packet = PacketRoom(slot).first(length);
  std::ranges::copy(std::span{pkt, length}, packet.begin());
  prvsly::FixRipFamily(packet, static_cast<unsigned>(AF_INET));
  prvsly::At(std::span{s_Network.lengths}, slot) = length;
  ++s_Network.count;
}

/** @brief The NeXT's Ethernet chip takes a packet, the oldest, if one waits
 *         and SLiRP runs. Previous's `ethernet.c` calls it as its receiver
 *         looks for the next packet (`enet_receive` takes it). The first
 *         `kLoggedFrames` after each start are logged before the chip's
 *         receiver sees them, so the chip's line about a frame it refused
 *         (`patches/previous/enet_log_modes.diff`) comes after the
 *         frame's. */
void enet_slirp_queue_poll() {
  if (!s_Network.started || s_Network.count == 0) {
    return;
  }
  const std::size_t slot = s_Network.first;
  const std::size_t length = prvsly::At(std::span{s_Network.lengths}, slot);
  s_Network.first = (s_Network.first + 1) % kQueuedPackets;
  --s_Network.count;
  const std::span<std::uint8_t> packet = PacketRoom(slot).first(length);
  ++s_Network.frames_to;
  LogFrame(s_Network.frames_to, "to", packet);
  enet_receive(packet.data(), static_cast<int>(length));
}

/**
 * @brief A packet from the NeXT, to SLiRP; dropped while SLiRP doesn't run.
 *        The first `kLoggedFrames` after each start are logged.
 * @param pkt The Ethernet frame; `NULL` is dropped.
 * @param pkt_len Its bytes, as Previous's Ethernet chip sent them; below
 *        `1` it is dropped.
 */
void enet_slirp_input(uint8_t *pkt, int pkt_len) {
  if (!s_Network.started || pkt == nullptr || pkt_len <= 0) {
    return;
  }
  ++s_Network.frames_from;
  LogFrame(s_Network.frames_from, "from", std::span{pkt, static_cast<std::size_t>(pkt_len)});
  slirp_input(pkt, pkt_len);
}

/** @brief Stops SLiRP, and forgets the packets waiting. Previous's
 *         `ethernet.c` calls it as the NeXT puts its Ethernet into reset
 *         and as Previous resets the Ethernet; the log hears
 *         `"network: SLiRP stopped"`. While stopped it does nothing. */
void enet_slirp_stop() {
  if (!s_Network.started) {
    return;
  }
  prvsly_log("network: SLiRP stopped");
  s_Network.started = false;
  s_Network.first = 0;
  s_Network.count = 0;
}

/** @brief Stops SLiRP and Previous's servers (`rpc_uninit`). Previous's
 *         `ethernet.c` calls it as it resets or closes the Ethernet. */
void enet_slirp_uninit() {
  enet_slirp_stop();
  rpc_uninit();
}

/**
 * @brief Sets SLiRP up, the first time, and starts it for the NeXT's
 *        Ethernet address, and Previous's servers again.
 *
 * Previous's `ethernet.c` calls it as the NeXT's Ethernet leaves its reset.
 * The first time it sets up SLiRP and `kForwards`; then, unless SLiRP runs
 * already or the queue's memory can't be had, it starts it with an empty
 * queue and logs the address. Previous's servers start again either way
 * (`rpc_reset`).
 *
 * @param mac The NeXT's Ethernet address, `kEthernetAddressBytes` bytes.
 */
void enet_slirp_start(uint8_t *mac) {
  if (!s_Network.initialized) {
    in_addr next_address{};
    slirp_init(&next_address);
    for (const Forward &forward : kForwards) {
      slirp_redir(0, forward.machine_port, next_address, forward.next_port);
    }
    s_Network.initialized = true;
  }
  if (!s_Network.started && (!s_Network.packets.Empty() || s_Network.packets.Allocate(kQueuedPackets * kPacketBytes))) {
    const std::span<const std::uint8_t> address{mac, prvsly::kEthernetAddressBytes};
    std::ranges::copy(address, std::span{client_ethaddr}.begin());
    prvsly::TextLine line;
    line << "network: SLiRP started for the NeXT's Ethernet address ";
    for (std::size_t at = 0; at < address.size(); ++at) {
      line << (at == 0 ? "" : ":") << prvsly::Hex{.value = prvsly::At(address, at), .digits = kHexDigits};
    }
    prvsly_log(line.CString());
    s_Network.first = 0;
    s_Network.count = 0;
    s_Network.rip_due = 0;
    s_Network.frames_from = 0;
    s_Network.frames_to = 0;
    s_Network.dropped = 0;
    s_Network.started = true;
  }
  rpc_reset();  // Previous's servers, and the addresses SLiRP routes to them
}

void prvsly_next_network_poll() {
  if (!s_Network.started) {
    return;
  }
  TakeDnsServer();
  prvsly_socket_set readable{};
  prvsly_socket_set writable{};
  prvsly_socket_set errors{};
  int count = -1;
  slirp_select_fill(&count, &readable, &writable, &errors);
  if (prvsly_socket_select(count + 1, &readable, &writable, &errors, nullptr) >= 0) {
    slirp_select_poll(&readable, &writable, &errors);
  }
  prvsly::PollServerSockets();  // SLiRP may just have passed them requests
  const std::uint64_t now = Timing_GetSaveTime();
  if (s_Network.rip_due == 0 || now + kRipSeconds < s_Network.rip_due) {
    s_Network.rip_due = now + kRipSeconds;  // the first time, or Previous's clock went back
  }
  if (now >= s_Network.rip_due) {
    slirp_rip_broadcast();  // the NeXT's routed learns its default route (10.0.2.2) from it
    s_Network.rip_due = now + kRipSeconds;
  }
}

void prvsly_next_network_read(prvsly_network_reading *reading) {
  *reading = prvsly_network_reading{.started = s_Network.started,
                                    .frames_from_next = s_Network.frames_from,
                                    .frames_to_next = s_Network.frames_to,
                                    .queued = static_cast<std::uint32_t>(s_Network.count),
                                    .dropped = s_Network.dropped};
}

/**
 * @brief Whether the host's clock has been set to the real time, which
 *        Previous's time server (`ntp_input` in `slirp/ntp.c`) asks before it
 *        answers the NeXT (`patches/previous/ntp_clock_set.diff`).
 * @return `true` if the clock shows a time it was set to
 *         (`prvsly::ClockIsSet()`); `false` if it counts from 1970, as the
 *         Pi's does until NTP sets it, or can't be read.
 */
bool host_clock_is_set() { return prvsly::ClockIsSet(static_cast<std::int64_t>(std::time(nullptr))); }

}  // extern "C"
