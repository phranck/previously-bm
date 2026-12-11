/**
 * @file host_platform.cpp
 * @brief The desktop as the machine under the admin: see `host_platform.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/admin/host_platform.hpp"

#include <unistd.h>

#include <fstream>

#ifdef __APPLE__
#include <sys/random.h>
#endif

#ifndef PRVSLY_VERSION
/// The version of a build that does not define one.
#define PRVSLY_VERSION "dev"  // NOLINT(cppcoreguidelines-macro-usage): the kernel build sets this macro on the command line, so the fallback has to be one too
#endif

#ifndef PRVSLY_PRODUCT
/// The product of a build that does not define one: the name the admin's About panel shows where it is given none.
#define PRVSLY_PRODUCT "Previously"  // NOLINT(cppcoreguidelines-macro-usage): the kernel build sets this macro on the command line, so the fallback has to be one too
#endif

#ifndef PRVSLY_COMMIT
/// The commit of a build that does not define one.
#define PRVSLY_COMMIT "dev"  // NOLINT(cppcoreguidelines-macro-usage): the kernel build sets this macro on the command line, so the fallback has to be one too
#endif

namespace prvsly::desktop {

namespace {

/// What the simulator calls itself as a model: `Desktop simulator`.
constexpr std::string_view kModelName = "Desktop simulator";

}  // namespace

std::string_view HostPlatform::Hostname() const {
  m_Hostname.fill('\0');
  static_cast<void>(gethostname(m_Hostname.data(), m_Hostname.size() - 1));  // a failure leaves the zeros, which read as no name
  return {m_Hostname.data()};
}

std::string_view HostPlatform::Product() const { return PRVSLY_PRODUCT; }

std::string_view HostPlatform::Version() const { return PRVSLY_VERSION; }

admin::MachineFacts HostPlatform::Facts() const {
  const auto uptime = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - m_Started);
  return {.model = kModelName, .commit = PRVSLY_COMMIT, .uptime_seconds = static_cast<std::uint32_t>(uptime.count()), .test_build = false, .boot = m_Boot.View()};
}

bool HostPlatform::ConfigReadable() const { return std::ifstream(m_ConfigPath).good(); }

bool HostPlatform::FillRandom(std::span<std::uint8_t> out) {
  return out.size() <= kRandomBytesMax && getentropy(out.data(), out.size()) == 0;
}

}  // namespace prvsly::desktop
