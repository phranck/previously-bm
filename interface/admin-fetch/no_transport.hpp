/**
 * @file no_transport.hpp
 * @brief A transport that is never ready, for a board without DNS and TLS of its own, such as the desktop admin.
 *
 * `Fetch()` asks `Ready()` before anything else and answers `kNotReady` where
 * it says no, so none of the other calls is ever reached; each of them still
 * answers a failure.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_NO_TRANSPORT_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_NO_TRANSPORT_HPP_

#include "interface/admin-fetch/fetch.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::fetch {

/** @brief A transport through which nothing is fetched. */
class NoTransport final : public Transport {
public:
  /**
   * @brief Whether a fetch can begin.
   * @return `false`, always.
   */
  [[nodiscard]] bool Ready() override { return false; }

  /**
   * @brief Resolves nothing.
   * @param host The host, unused.
   * @return None.
   */
  [[nodiscard]] std::optional<Ipv4Address> Resolve([[maybe_unused]] std::string_view host) override { return std::nullopt; }

  /**
   * @brief Connects nowhere.
   * @param address Unused.
   * @param host Unused.
   * @param port Unused.
   * @param silence_seconds Unused.
   * @return `false`.
   */
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the signature is fetch::Transport::Open()'s.
  [[nodiscard]] bool Open([[maybe_unused]] const Ipv4Address &address, [[maybe_unused]] std::string_view host, [[maybe_unused]] std::uint16_t port,
                          [[maybe_unused]] unsigned silence_seconds) override {
    return false;
  }

  /**
   * @brief Sends nothing.
   * @param bytes Unused.
   * @return `false`.
   */
  [[nodiscard]] bool Send([[maybe_unused]] std::span<const std::uint8_t> bytes) override { return false; }

  /**
   * @brief Receives nothing.
   * @param into Unused.
   * @return None.
   */
  [[nodiscard]] std::optional<std::size_t> Receive([[maybe_unused]] std::span<std::uint8_t> into) override { return std::nullopt; }

  /** @brief Closes nothing, as nothing is open. */
  void Close() override {}
};

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_NO_TRANSPORT_HPP_
