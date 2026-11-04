/**
 * @file known_systems.cpp
 * @brief The systems the admin knows: see `known_systems.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/known_systems.hpp"

#include <algorithm>

namespace prvsly::admin {

// Every archive's name ends in the suffix the unpacked folder's name leaves off.
static_assert(std::ranges::all_of(kKnownSystems, [](const KnownSystem &system) { return system.archive.ends_with(kArchiveSuffix); }),
              "every archive is a .7z");

const KnownSystem *FindSystem(std::string_view identifier) {
  const auto *found = std::ranges::find(kKnownSystems, identifier, &KnownSystem::identifier);
  return found == kKnownSystems.end() ? nullptr : found;
}

std::string_view UnpackedFolderName(const KnownSystem &system) { return system.archive.substr(0, system.archive.size() - kArchiveSuffix.size()); }

}  // namespace prvsly::admin
