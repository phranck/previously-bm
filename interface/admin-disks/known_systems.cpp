/**
 * @file known_systems.cpp
 * @brief The systems the admin knows: see `known_systems.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/known_systems.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly::admin {

// Every archive's name ends in the suffix the unpacked folder's name leaves off.
static_assert(std::ranges::all_of(kKnownSystems, [](const KnownSystem &system) { return system.archive.ends_with(kArchiveSuffix); }),
              "every archive is a .7z");

const KnownSystem *FindSystem(std::string_view identifier) {
  const auto *found = std::ranges::find(kKnownSystems, identifier, &KnownSystem::identifier);
  return found == kKnownSystems.end() ? nullptr : found;
}

std::string_view ReleaseOf(const KnownSystem &system) { return system.identifier.substr(system.identifier.rfind(kReleaseMark) + 1); }

// Every identifier names its release after the mark; `known_systems_test.cpp` checks that no two name the same one.
static_assert(std::ranges::all_of(kKnownSystems, [](const KnownSystem &system) { return system.identifier.find(kReleaseMark) != std::string_view::npos; }),
              "every identifier names its release");

const KnownSystem *FindSystemOfRelease(std::string_view text) {
  std::string_view line = text.substr(0, text.find(kReleaseLineEnd));
  while (!line.empty()) {
    const std::size_t end = std::min(line.find(kReleaseWordMark), line.size());
    const std::string_view word = line.substr(0, end);
    line.remove_prefix(std::min(end + 1, line.size()));
    const auto *found = std::ranges::find_if(kKnownSystems, [word](const KnownSystem &system) { return !word.empty() && ReleaseOf(system) == word; });
    if (found != kKnownSystems.end()) {
      return found;
    }
  }
  return nullptr;
}

std::string_view UnpackedFolderName(const KnownSystem &system) { return system.archive.substr(0, system.archive.size() - kArchiveSuffix.size()); }

}  // namespace prvsly::admin
