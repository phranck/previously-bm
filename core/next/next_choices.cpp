/**
 * @file next_choices.cpp
 * @brief The choices a NeXT's settings offer: see `next_choices.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_choices.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <cmath>
#include <ranges>

namespace prvsly::next {

namespace {

/// A Turbo's banks for each size, 8 to 128 MB (`defsize[1]`, `[3]`, `[5]`,
/// `[7]` and `[8]` in Previous's `dlgMemory.c`).
constexpr std::array<Banks, 5> kTurboMemory{{{8, 0, 0, 0}, {8, 8, 0, 0}, {8, 8, 8, 8}, {32, 32, 0, 0}, {32, 32, 32, 32}}};
/// A Color's, 8 to 32 MB, the same as a Turbo's (`defsize[1]`, `[3]`, `[5]`).
constexpr std::array<Banks, 3> kColorMemory{{{8, 0, 0, 0}, {8, 8, 0, 0}, {8, 8, 8, 8}}};
/// A monochrome cube's, 8 to 64 MB (`defsize[0]`, `[2]`, `[4]`, `[6]`).
constexpr std::array<Banks, 4> kCubeMemory{{{4, 4, 0, 0}, {16, 0, 0, 0}, {16, 16, 0, 0}, {16, 16, 16, 16}}};
/// A monochrome NeXTstation's, 8 to 32 MB, the cube's first three.
constexpr std::span<const Banks> kStationMemory = std::span{kCubeMemory}.first(3);

}  // namespace

std::optional<std::size_t> MachineOf(Model model, bool turbo, bool color) {
  const auto found = std::ranges::find_if(kMachines, [&](const Machine &machine) {
    return machine.model == model && machine.turbo == turbo && machine.color == color;
  });
  if (found == kMachines.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - kMachines.begin());
}

std::size_t VariantsOf(Model model) {
  // The models a board comes in are the first of them: a later one it comes
  // in without an earlier one would leave a gap in the radio buttons.
  std::size_t count = 0;
  while (count < kVariants.size() && MachineOf(model, count)) {
    ++count;
  }
  return count;
}

std::optional<std::size_t> MachineOf(Model model, std::size_t variant) {
  if (variant >= kVariants.size()) {
    return std::nullopt;
  }
  const Variant &chosen = At(std::span{kVariants}, variant);
  return MachineOf(model, chosen.turbo, chosen.color);
}

std::size_t MachineFor(Model model, std::size_t variant) {
  // The first of `kMachines` of a board is its Standard.
  const auto standard = static_cast<std::size_t>(std::ranges::find(kMachines, model, &Machine::model) - kMachines.begin());
  return MachineOf(model, variant).value_or(standard);
}

std::size_t ModelPlaceOf(Model model) { return static_cast<std::size_t>(std::ranges::find(kModels, model) - kModels.begin()); }

std::size_t VariantOf(const Machine &machine) {
  const auto found = std::ranges::find_if(
      kVariants, [&machine](const Variant &variant) { return variant.turbo == machine.turbo && variant.color == machine.color; });
  return static_cast<std::size_t>(found - kVariants.begin());
}

std::span<const Banks> MemoryOf(const Machine &machine) {
  if (machine.turbo) {
    return kTurboMemory;
  }
  if (machine.color) {
    return kColorMemory;
  }
  return machine.model == Model::Station ? kStationMemory : std::span<const Banks>{kCubeMemory};
}

std::optional<std::size_t> MemorySizeOf(const Machine &machine, const Banks &banks) {
  const std::span<const Banks> sizes = MemoryOf(machine);
  const auto found = std::ranges::find(sizes, banks);
  if (found == sizes.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - sizes.begin());
}

std::size_t MouseSpeedOf(float scale) {
  const auto nearest = std::ranges::min_element(
      kMouseSpeeds, [scale](const MouseSpeed &one, const MouseSpeed &other) {
        return std::fabs(one.scale - scale) < std::fabs(other.scale - scale);
      });
  return static_cast<std::size_t>(nearest - kMouseSpeeds.begin());
}

}  // namespace prvsly::next
