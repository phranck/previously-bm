/**
 * @file kept_body.hpp
 * @brief A sink that keeps a whole fetched body in memory, for an answer that is read once it is whole, such as archive.org's metadata or GitHub's list of releases.
 *
 * `FetchRequest::most_bytes` bounds what it keeps, so a body that never
 * ends is cut off by `Fetch()` rather than read until the memory runs out.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FETCH_KEPT_BODY_HPP_
#define PRVSLY_INTERFACE_ADMIN_FETCH_KEPT_BODY_HPP_

#include "interface/admin-fetch/response_reader.hpp"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace prvsly::fetch {

/** @brief A sink that keeps every piece of a body, in order. */
class KeptBody final : public BodySink {
public:
  /**
   * @brief Keeps the next piece.
   * @param piece The piece.
   * @return `true`, always: the fetch's `most_bytes` is what stops a body that is too long.
   */
  bool Take(std::span<const std::uint8_t> piece) override {
    bytes.insert(bytes.end(), piece.begin(), piece.end());
    return true;
  }

  /**
   * @brief The body as text.
   * @return A view of `bytes`, valid until the next `Take()`.
   */
  [[nodiscard]] std::string_view Text() const { return {reinterpret_cast<const char *>(bytes.data()), bytes.size()}; }  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the body's bytes as text

  std::vector<std::uint8_t> bytes{};  ///< The body so far; empty at the start.
};

}  // namespace prvsly::fetch

#endif  // PRVSLY_INTERFACE_ADMIN_FETCH_KEPT_BODY_HPP_
