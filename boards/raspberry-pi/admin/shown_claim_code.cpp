/**
 * @file shown_claim_code.cpp
 * @brief The admin's claim code as the Pi shows it: see `shown_claim_code.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_claim_code.hpp"

#include "interface/admin-access/claim_code.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>

namespace prvsly {

namespace {

/// The code packed into one word, its first digit in the word's first byte; the bytes after the last digit are `0`.
using PackedCode = std::uint64_t;

/// The bytes of a packed code, as `std::bit_cast` gives them and takes them back.
using CodeBytes = std::array<char, sizeof(PackedCode)>;

static_assert(admin::kClaimCodeDigits <= sizeof(PackedCode), "every digit of a code has a byte of the word");
static_assert(std::atomic<PackedCode>::is_always_lock_free, "the emulator's core reads the word without a lock");

/// The word without a code: `0`, every byte the end of the digits.
constexpr PackedCode kNoCode = 0;

/// The one code shown, packed (`Packed()`); `kNoCode` at the start. The word is the whole publication and orders no other memory, so it is stored and loaded relaxed.
std::atomic<PackedCode> s_nShown{kNoCode};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one code the Pi shows, see the header

/**
 * @brief A code packed into one word.
 * @param code The digits; only the first `admin::kClaimCodeDigits` are packed.
 * @return The word, its first digit in the first byte and `0` in the bytes after the last; `kNoCode` for no digits.
 */
PackedCode Packed(std::string_view code) {
  CodeBytes bytes{};
  std::copy_n(code.begin(), std::min(code.size(), admin::kClaimCodeDigits), bytes.begin());
  return std::bit_cast<PackedCode>(bytes);
}

}  // namespace

void PublishClaimCode(std::optional<std::string_view> code) {
  s_nShown.store(code ? Packed(*code) : kNoCode, std::memory_order_relaxed);
}

std::size_t PublishedClaimCode(std::span<char> out) {
  const auto bytes = std::bit_cast<CodeBytes>(s_nShown.load(std::memory_order_relaxed));
  const std::string_view packed{bytes.data(), admin::kClaimCodeDigits};
  const std::string_view digits = packed.substr(0, std::min(packed.find('\0'), out.size()));
  std::ranges::copy(digits, out.begin());
  return digits.size();
}

}  // namespace prvsly
