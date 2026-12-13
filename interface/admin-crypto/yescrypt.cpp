/**
 * @file yescrypt.cpp
 * @brief The yescrypt check over Openwall's yescrypt (`yescrypt.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-crypto/yescrypt.hpp"

#include "core/text/text_bytes.hpp"
#include "interface/admin-crypto/crypt_alphabet.hpp"
#include "interface/admin-crypto/same_bytes.hpp"
#include "interface/admin-crypto/yescrypt_steps.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <yescrypt.h>

namespace prvsly::crypto {

namespace {

/// The steps one call of `prvsly_yescrypt_two_steps()` stands for: `2`.
constexpr std::uint32_t kStepsACall = 2;

/**
 * The yield of the check that runs; null outside a check and in one without
 * a yield. Only the thread that runs the check touches it: yescrypt calls
 * `prvsly_yescrypt_two_steps()` on the thread that called it, and one check
 * runs at a time (`YescryptMatches()`).
 */
ScryptYield g_yield = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): yescrypt's C calls a plain function

/// The steps since the last yield, from `0` to `kScryptYieldEvery`; `0` by default. The check's thread alone touches it, as `g_yield`.
std::uint32_t g_steps = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): counted by the plain function yescrypt's C calls

/**
 * @brief The part of a workspace yescrypt works in.
 * @param workspace Any memory.
 * @return `kYescryptRegionBytes` bytes of @p workspace from its first
 *         address that is a multiple of `kYescryptAlignment`; empty where
 *         @p workspace does not hold them.
 */
std::span<std::uint8_t> Region(std::span<std::uint8_t> workspace) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): an address as a number, to align it
  const auto address = reinterpret_cast<std::uintptr_t>(workspace.data());
  const std::size_t skipped = (kYescryptAlignment - (address % kYescryptAlignment)) % kYescryptAlignment;
  if (workspace.size() < skipped || workspace.size() - skipped < kYescryptRegionBytes) {
    return {};
  }
  return workspace.subspan(skipped, kYescryptRegionBytes);
}

}  // namespace

bool IsYescryptLine(std::string_view line) {
  if (!line.starts_with(kYescryptImagerSetting)) {
    return false;
  }
  const std::string_view rest = line.substr(kYescryptImagerSetting.size());
  const std::size_t salt_end = rest.find('$');
  if (salt_end == std::string_view::npos) {
    return false;
  }
  const std::string_view salt = rest.substr(0, salt_end);
  const std::string_view hash = rest.substr(salt_end + 1);
  return !salt.empty() && salt.size() <= kYescryptSaltCharsMax && hash.size() == kYescryptHashChars && IsCryptText(salt) &&
         IsCryptText(hash);
}

bool YescryptMatches(std::span<const std::uint8_t> password, std::string_view line, std::span<std::uint8_t> workspace,
                     ScryptYield yield) {
  const std::span<std::uint8_t> region = Region(workspace);
  if (!IsYescryptLine(line) || region.empty()) {
    return false;
  }
  // yescrypt reads its setting up to a NUL and writes the line it makes with one, so each has a byte more than a line.
  std::array<std::uint8_t, kYescryptLineBytesMax + 1> setting{};
  std::ranges::copy(BytesOfText(line), setting.begin());
  std::array<std::uint8_t, kYescryptLineBytesMax + 1> made{};
  // yescrypt allocates nothing while the region it is handed holds what its setting needs, which
  // kYescryptRegionBytes is for the one setting IsYescryptLine() takes.
  yescrypt_local_t local{};
  if (yescrypt_init_local(&local) != 0) {
    return false;
  }
  local.aligned = region.data();
  local.aligned_size = region.size();
  // A password of no bytes has no address, and yescrypt copies from the address it is given.
  const std::uint8_t no_bytes = 0;
  g_steps = 0;
  g_yield = yield;
  const std::uint8_t *const result = yescrypt_r(nullptr, &local, password.empty() ? &no_bytes : password.data(), password.size(),
                                                setting.data(), nullptr, made.data(), made.size());
  g_yield = nullptr;
  if (local.base != nullptr) {
    // yescrypt took memory of its own, which a region of kYescryptRegionBytes keeps it from: the check refuses
    // rather than answer from memory nobody planned for.
    static_cast<void>(yescrypt_free_local(&local));
    return false;
  }
  if (result == nullptr) {
    return false;
  }
  return SameBytes(std::span<const std::uint8_t>{made}.first(line.size()), BytesOfText(line));
}

}  // namespace prvsly::crypto

extern "C" void prvsly_yescrypt_two_steps(void) {
  using prvsly::crypto::g_steps;
  using prvsly::crypto::g_yield;
  g_steps += prvsly::crypto::kStepsACall;
  if (g_steps < prvsly::crypto::kScryptYieldEvery) {
    return;
  }
  g_steps = 0;
  if (g_yield != nullptr) {
    g_yield();
  }
}
