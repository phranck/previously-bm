/**
 * @file utcp_open.cpp
 * @brief Whether the UTCP routes answer: see `utcp_open.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/utcp_open.hpp"

#include "core/settings/settings.h"

#include <atomic>

namespace {

/// Whether the UTCP routes answer: `PRVSLY_SETTING_UTCP_DEFAULT`, `true`,
/// until `prvsly::SetUtcpOpen()` stores the setting. One core stores it while
/// another loads it, so it is atomic.
std::atomic<bool> s_UtcpOpen{PRVSLY_SETTING_UTCP_DEFAULT};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one switch every core shares, see above

}  // namespace

namespace prvsly {

void SetUtcpOpen(bool open) { s_UtcpOpen.store(open, std::memory_order_release); }

bool UtcpOpen() { return s_UtcpOpen.load(std::memory_order_acquire); }

}  // namespace prvsly
