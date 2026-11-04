/**
 * @file profile.cpp
 * @brief Where the emulator's thread spends its time: see `profile.h`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/profile/profile.h"

#include "core/memory/span_at.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace {

/// The kinds there are: `PRVSLY_PROFILE_KINDS`, `5`. It sizes `kNames` and
/// `s_Seconds`, so a kind added before `PRVSLY_PROFILE_KINDS` needs its name
/// in `kNames` as well.
constexpr std::size_t kKinds = PRVSLY_PROFILE_KINDS;

/// The log's word for each kind, in the order of `enum prvsly_profile_kind`:
/// `"frames"`, `"network"`, `"sound"`, `"files"` and `"sleeping"`.
/// `prvsly_profile_name()` gives them, and the report in
/// `emulator/previous/machine/front_end.cpp` writes each before its share.
constexpr std::array<const char *, kKinds> kNames{"frames", "network", "sound", "files", "sleeping"};

/// The time spent on each kind since it was last taken, in seconds, from `0`
/// up; each starts at `0`. `prvsly_profile_add()` adds to it and
/// `prvsly_profile_take()` gives it and sets it back to `0`. Only the
/// emulator's thread touches it.
std::array<double, kKinds> s_Seconds{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the emulator's one profile, see above

/**
 * @brief Whether a kind is one of those there are.
 * @param kind Any value of the enum's type.
 * @return `true` from `PRVSLY_PROFILE_FRAMES` to `PRVSLY_PROFILE_SLEEP`,
 *         `false` for `PRVSLY_PROFILE_KINDS` and anything outside.
 */
bool Known(enum prvsly_profile_kind kind) {
  return kind >= PRVSLY_PROFILE_FRAMES && kind < PRVSLY_PROFILE_KINDS;
}

}  // namespace

extern "C" {

void prvsly_profile_add(enum prvsly_profile_kind kind, double seconds) {
  if (Known(kind)) {
    prvsly::At(std::span{s_Seconds}, static_cast<std::size_t>(kind)) += seconds;
  }
}

double prvsly_profile_take(enum prvsly_profile_kind kind) {
  if (!Known(kind)) {
    return 0.0;
  }
  double &seconds = prvsly::At(std::span{s_Seconds}, static_cast<std::size_t>(kind));
  const double taken = seconds;
  seconds = 0.0;
  return taken;
}

const char *prvsly_profile_name(enum prvsly_profile_kind kind) {
  return Known(kind) ? prvsly::At(std::span{kNames}, static_cast<std::size_t>(kind)) : "";
}

}  // extern "C"
