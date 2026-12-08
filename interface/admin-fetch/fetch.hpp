/**
 * @file fetch.hpp
 * @brief The admin's HTTPS client: one GET to an allowed host, its redirects followed only to allowed hosts, its body handed on piece by piece.
 *
 * The software lookup asks archive.org for an item's files, and a download
 * fetches a catalog CD image. Both go through `Fetch()`, which knows HTTP
 * and the rules and nothing of the network: the board hands it a
 * `Transport` that resolves a name, opens a TLS connection that verifies the
 * host's certificate, and moves bytes. As the Python admin's
 * `fetching.open_url()` does, every address, the first and each redirect's,
 * has to be https and name one of the request's hosts, or nothing is asked.
 * On top of that a host has to resolve to an address on the public internet
 * (`IsPublicAddress()`), so an allowed name that points into the Pi's own
 * network reaches nothing there. Logic only, so `fetch_test.cpp` tests every
 * rule on the host with a transport of its own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_FETCH_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_FETCH_HPP_

#include "interface/admin-fetch/allowed_hosts.hpp"
#include "interface/admin-fetch/response_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::fetch {

/// The most redirects one fetch follows: `5`. One more ends it as `FetchOutcome::kRedirectLoop`.
inline constexpr int kRedirectsMax = 5;

/// The bytes `Fetch()` receives at once: `16384`, the most plaintext one TLS record carries (RFC 8446 section 5.1), so a record arrives in one `Transport::Receive()`, as mbed TLS hands over at most one record per read.
inline constexpr std::size_t kReceiveBytes = 16384;

/** @brief What carries a fetch's bytes: the board's DNS and TLS. */
class Transport {
public:
  Transport() = default;
  Transport(const Transport &) = delete;
  Transport &operator=(const Transport &) = delete;
  Transport(Transport &&) = delete;
  Transport &operator=(Transport &&) = delete;
  virtual ~Transport() = default;

  /**
   * @brief Whether a fetch can begin: the network is up and the clock is set, which a certificate's dates are checked against.
   * @return `true` where it can.
   */
  [[nodiscard]] virtual bool Ready() = 0;

  /**
   * @brief Resolves a host to an IPv4 address.
   * @param host A host as `ReadWebAddress()` gives it.
   * @return Its address; none where it resolves to none.
   */
  [[nodiscard]] virtual std::optional<Ipv4Address> Resolve(std::string_view host) = 0;

  /**
   * @brief Opens a TLS connection, closing one still open.
   * @param address Where to connect.
   * @param host The host the certificate has to name, sent as the server name too.
   * @param port The port, from `1` to `65535`.
   * @param silence_seconds How long the handshake, and each later `Receive()`, may wait for a byte before the connection counts as gone.
   * @return `true` once the handshake is done and the certificate verified against the trusted roots, for @p host, and in its dates; `false` for any failure.
   */
  [[nodiscard]] virtual bool Open(const Ipv4Address &address, std::string_view host, std::uint16_t port, unsigned silence_seconds) = 0;

  /**
   * @brief Sends bytes over the open connection.
   * @param bytes All of them go.
   * @return `true` once they went; `false` where the connection failed.
   */
  [[nodiscard]] virtual bool Send(std::span<const std::uint8_t> bytes) = 0;

  /**
   * @brief Receives the next bytes over the open connection.
   * @param into Where they go.
   * @return How many arrived, from `1` to `into.size()`; `0` where the server closed the connection; none where it failed or stayed silent for the time `Open()` was given.
   */
  [[nodiscard]] virtual std::optional<std::size_t> Receive(std::span<std::uint8_t> into) = 0;

  /** @brief Closes the connection, where one is open. */
  virtual void Close() = 0;
};

/** @brief What one fetch asks. */
struct FetchRequest {
  std::string_view address{};                ///< The https address to fetch; empty by default, which is no address.
  std::span<const AllowedHost> hosts{};      ///< The hosts it and its redirects may reach; none by default, which allows none.
  std::string_view accept{};                 ///< The `Accept` header's value, such as `"application/json"`; empty by default, which sends none.
  std::uint64_t most_bytes = 0;              ///< The most bytes the body may have; more end the fetch as `kTooLong`. `0` by default, which allows an empty body only.
  unsigned silence_seconds = 0;              ///< How long the transport may wait for a byte (`Transport::Open()`); `0` by default, which the transport takes as its own shortest wait.
};

/// How a fetch ended.
enum class FetchOutcome : std::uint8_t {
  kDone,          ///< The body is whole and went to the sink. The default.
  kNotAllowed,    ///< The address or a redirect is no https address of an allowed host, or a host resolved to an address that is not public.
  kNotReady,      ///< The transport is not ready (`Transport::Ready()`); nothing was asked.
  kUnreachable,   ///< A host did not resolve, the connection or its certificate failed, or the server went silent.
  kStatus,        ///< The server answered with a status other than `2xx` and a redirect, which `FetchResult::status` holds.
  kUnreadable,    ///< The response is none `ResponseReader` reads, a redirect without a `Location`, or a body that ended early.
  kTooLong,       ///< The body is longer than `FetchRequest::most_bytes`.
  kStopped,       ///< The sink asked to stop.
  kRedirectLoop,  ///< More than `kRedirectsMax` redirects.
};

/**
 * @brief How a fetch ended, as a log line names it.
 * @param outcome Any outcome.
 * @return Its enumerator's name without the `k`, in lowercase words: `"done"`, `"not allowed"`, `"not ready"`, `"unreachable"`, `"status"`, `"unreadable"`, `"too long"`, `"stopped"` or `"redirect loop"`.
 */
[[nodiscard]] std::string_view OutcomeName(FetchOutcome outcome);

/** @brief What one fetch gave. */
struct FetchResult {
  FetchOutcome outcome = FetchOutcome::kDone;  ///< How it ended; `kDone` by default.
  int status = 0;                              ///< The last response's status, `0` where none arrived; `0` by default.
  std::uint64_t bytes = 0;                     ///< How many bytes of the body went to the sink; `0` by default.
};

/**
 * @brief Fetches an https address and hands its body to a sink.
 *
 * Sends `GET` with `Host`, `User-Agent: Previously`, `Accept` where the
 * request names one, `Accept-Encoding: identity` and `Connection: close`,
 * and reads the response with a `ResponseReader`. A `301`, `302`, `303`,
 * `307` or `308` is followed to its `Location`, an https address or a path
 * from `/` on the same host and port, each checked as the first address is.
 * The connection is closed before this returns.
 *
 * @param transport The board's DNS and TLS.
 * @param request What to fetch, and its limits.
 * @param sink Where the body goes; a body that ends badly has given it its first bytes already.
 * @return How it ended, the last status and the bytes given.
 */
[[nodiscard]] FetchResult Fetch(Transport &transport, const FetchRequest &request, BodySink &sink);

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_FETCH_HPP_
