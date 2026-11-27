/**
 * @file call_site.hpp
 * @brief Checks that a message of Circle names the place of a test's call by its return address.
 *
 * A test calls `MarkCallSite()` right before the call it checks, in the same function. Circle's message has to
 * name a return address at most `kCallSiteBytes` after the one `MarkCallSite()` noted, which lies in the test's
 * own function, and not in one of Circle's classes the call went through. The scheduler test and the property
 * tag test use it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_CALL_SITE_HPP_
#define PRVSLY_TESTS_CIRCLE_CALL_SITE_HPP_

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace prvsly::test {

/// How Circle's messages introduce a return address: `"return address 0x"`, followed by its hex digits.
inline constexpr const char *kReturnAddressMark = "return address 0x";
/// The base of the return address's digits: `16`.
inline constexpr int kHexBase = 16;
/// How far after `MarkCallSite()`'s own return address the return address of the next call may lie, in bytes:
/// `64`. The two calls follow each other in one function, a few instructions apart, while the code of Circle's
/// classes lies in their own objects, far from the test's.
inline constexpr std::uintptr_t kCallSiteBytes = 64;

/// The return address of the last `MarkCallSite()`, which is the place of the call that follows it; `nullptr`
/// before the first.
inline const void *g_CallSite = nullptr;

/**
 * @brief Notes the place of the call that follows it in the same function: its own return address, which
 *        `NamesCallSite()` compares with the one a message of Circle names.
 */
[[gnu::noinline]] inline void MarkCallSite() { g_CallSite = __builtin_return_address(0); }

/**
 * @brief Whether a message names the place of the call after the last `MarkCallSite()`.
 * @param message A message of Circle.
 * @return `true` if it holds `kReturnAddressMark` with an address at most `kCallSiteBytes` after `g_CallSite`.
 */
inline bool NamesCallSite(const std::string &message) {
  const std::size_t mark = message.find(kReturnAddressMark);
  if (mark == std::string::npos) {
    return false;
  }
  const char *const digits = message.c_str() + mark + std::strlen(kReturnAddressMark);
  const auto address = static_cast<std::uintptr_t>(std::strtoull(digits, nullptr, kHexBase));
  const auto site = reinterpret_cast<std::uintptr_t>(g_CallSite);
  return address > site && address - site <= kCallSiteBytes;
}

}  // namespace prvsly::test

#endif  // PRVSLY_TESTS_CIRCLE_CALL_SITE_HPP_
