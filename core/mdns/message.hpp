/**
 * @file message.hpp
 * @brief Multicast DNS messages about a host's address: reading the
 *        questions and answers that concern it, and writing its own.
 *
 * What a host needs to answer to `name.local` (RFC 6762): whether a query
 * asks for its address, which addresses a response gives for its name, and
 * the probe, the announcement and the answers it sends itself. Names are
 * compared as DNS compares them, `"a"` to `"z"` matching `"A"` to `"Z"`
 * (RFC 6762 section 16). Compressed names (RFC 1035 section 4.1.4) are
 * followed backwards only and a bounded number of times, so a malformed
 * message can neither run past its end nor go round in a loop; one that
 * is malformed counts as saying nothing.
 *
 * The messages written carry the name in full, without compression, as
 * each name appears at most twice in them.
 *
 * The responder (`responder.hpp`) is the one user.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_MDNS_MESSAGE_HPP_
#define PRVSLY_CORE_MDNS_MESSAGE_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::mdns {

/// The UDP port of Multicast DNS: `5353` (RFC 6762 section 2). The Pi's
/// responder listens on it and sends to the group on it (`ResponderTask::Run`
/// in `boards/raspberry-pi/network/responder.cpp`). A query from any other
/// port gets a legacy unicast answer (`Responder::Receive`).
constexpr std::uint16_t kPort = 5353;
/// An IPv4 address, its four bytes in network order; all `0` for none.
using Address = std::array<std::uint8_t, 4>;
/// The IPv4 group every query goes to: `224.0.0.251` (RFC 6762 section 3).
/// The Pi's responder joins it and sends every message that isn't a legacy
/// answer to it.
constexpr Address kGroup = {224, 0, 0, 251};
/// The TTL of the host's address record: 120 s (RFC 6762 section 10). The
/// announcement, the multicast answer and the record a probe proposes carry
/// it, so neighbors keep the address that long.
constexpr std::uint32_t kHostTtlSeconds = 120;
/// The TTL of a legacy unicast answer: 10 s, the most RFC 6762 section 6.7
/// allows.
constexpr std::uint32_t kLegacyTtlSeconds = 10;
/// The most bytes a message written here takes: `256`, room for two names
/// of a label at most `kLabelMax` long, with `local`, and what surrounds
/// them. The `Write` functions need that much room to be sure of writing,
/// and the responder's buffer has it (`Responder`'s `m_Out`).
constexpr std::size_t kWrittenMax = 256;
/// The longest label of a name: `63` (RFC 1035 section 2.3.4). The `Write`
/// functions write nothing for a longer hostname. The Pi's hostnames have at
/// most `30` characters (`PRVSLY_HOSTNAME_LENGTH_MAX` in
/// `core/settings/settings.h`), `33` with a suffix up to `-99`.
constexpr std::size_t kLabelMax = 63;

/// The record types this module reads and writes.
enum class Type : std::uint16_t {
  /// An IPv4 address: `1`. `FindQuestion()` answers a question for it,
  /// `FindRival()` reads records of it, and every record written is one.
  kA = 1,
  /// Every type, as a question: `255`. `FindQuestion()` answers it as one
  /// for the address, and a probe asks it.
  kAny = 255,
};

/** @brief A query's question for the host's address. */
struct Question {
  /// The query's ID, from `0` to `65535`, which a legacy unicast answer
  /// repeats; `0` by default.
  std::uint16_t id = 0;
  /// What it asks for: `Type::kA`, the default, for the address, or
  /// `Type::kAny` for everything. A legacy unicast answer repeats it in its
  /// question.
  Type type = Type::kA;
};

/** @brief The two addresses a response is read against. */
struct Addresses {
  /// The host's own; all `0` by default, and while it has none.
  Address own{};
  /// The response's sender's; all `0` by default.
  Address sender{};
};

/**
 * @brief Finds a query's question for a host's address.
 *
 * The responder answers a query once it serves the name
 * (`Responder::Receive`).
 *
 * @param message The message as received, any bytes.
 * @param host The host's name, without `.local`, compared without regard to
 *        case.
 * @return The question if the message is a standard query that asks for
 *         `host.local`'s A record or for any of its records, in class IN;
 *         `std::nullopt` for anything else, and for a malformed message.
 */
std::optional<Question> FindQuestion(std::span<const std::uint8_t> message, std::string_view host);

/**
 * @brief Finds another host that claims a host's name in a response.
 *
 * Only a host claims a name for itself: an A record of class IN for
 * `host.local`, in any section, whose address is the response's sender's
 * and not the host's. A record that gives another address than its
 * sender's is a proxy's answer for someone else. A router that answers
 * from its DHCP leases gives such records, and one of them can still be an
 * address the host had before; RFC 6762 section 9 lets proxies answer, and
 * such an answer says nothing about who has the name now. A rival makes the
 * responder take the next name (`Responder::Receive`).
 *
 * @param message The message as received, any bytes.
 * @param host The host's name, without `.local`, compared without regard to
 *        case.
 * @param addresses The host's own address and the response's sender's.
 * @return The other host's address; `std::nullopt` if the message claims
 *         nothing of the kind, is no standard response, or is malformed.
 */
std::optional<Address> FindRival(std::span<const std::uint8_t> message, std::string_view host,
                                 const Addresses &addresses);

/**
 * @brief Writes the host's announcement, which also answers a multicast
 *        query.
 *
 * A response with ID `0` and no question (RFC 6762 section 6), whose A
 * record carries the cache-flush bit, so that neighbors drop what they
 * had for the name (section 10.2), and `kHostTtlSeconds`.
 *
 * @param out Where to write it; at least `kWrittenMax` bytes to be sure it
 *        fits.
 * @param host The host's name, without `.local`; `1` to `kLabelMax`
 *        characters.
 * @param address The host's address, any.
 * @return The bytes written, at most `kWrittenMax`; `0` if @p host is
 *         empty or too long, or @p out too small.
 */
std::size_t WriteAnnouncement(std::span<std::uint8_t> out, std::string_view host, const Address &address);

/**
 * @brief Writes the answer to a query from another port than `kPort`.
 *
 * A conventional unicast DNS response (RFC 6762 section 6.7): the query's
 * ID, its question, and the A record without the cache-flush bit, with
 * `kLegacyTtlSeconds`.
 *
 * @param out Where to write it; at least `kWrittenMax` bytes to be sure it
 *        fits.
 * @param host The host's name, without `.local`; `1` to `kLabelMax`
 *        characters.
 * @param address The host's address, any.
 * @param question The query's question, as `FindQuestion()` found it.
 * @return The bytes written, at most `kWrittenMax`; `0` if @p host is
 *         empty or too long, or @p out too small.
 */
std::size_t WriteLegacyAnswer(std::span<std::uint8_t> out, std::string_view host, const Address &address,
                              const Question &question);

/**
 * @brief Writes a probe for the host's name.
 *
 * A query with one question for any record of `host.local`, asking for
 * unicast responses, with the record the host proposes in its authority
 * section (RFC 6762 sections 8.1 and 8.2).
 *
 * @param out Where to write it; at least `kWrittenMax` bytes to be sure it
 *        fits.
 * @param host The host's name, without `.local`; `1` to `kLabelMax`
 *        characters.
 * @param address The host's address, any.
 * @return The bytes written, at most `kWrittenMax`; `0` if @p host is
 *         empty or too long, or @p out too small.
 */
std::size_t WriteProbe(std::span<std::uint8_t> out, std::string_view host, const Address &address);

}  // namespace prvsly::mdns

#endif  // PRVSLY_CORE_MDNS_MESSAGE_HPP_
