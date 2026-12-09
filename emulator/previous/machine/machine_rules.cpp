/**
 * @file machine_rules.cpp
 * @brief What the NeXT's machine works out without Previous: see
 *        `machine_rules.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/machine_rules.hpp"

#include "core/memory/span_at.hpp"
#include "core/next/next_folder.hpp"
#include "core/text/any_case.hpp"
#include "core/text/trim.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

namespace prvsly {

namespace {

/// A 68030 ROM's size: 64 KiB, `65536` bytes; a file of it is a 68030 ROM.
constexpr std::uint64_t k68030RomBytes = std::uint64_t{64} * 1024U;
/// The others': 128 KiB, `131072` bytes; its name tells a Turbo's from a
/// 68040's.
constexpr std::uint64_t k68040RomBytes = std::uint64_t{128} * 1024U;
/// The Turbos' ROM's revision, as Previous names it: `"v74"`, in any case,
/// which makes a 128K ROM without a major revision in its name a Turbo's.
constexpr std::string_view kTurboRevision = "v74";
/// What separates a path's folders: `"/"`.
constexpr std::string_view kSeparator = "/";
/// The 68040 machines' ROMs' major revision: `'2'`.
constexpr char k68040Major = '2';
/// The Turbos': `'3'`.
constexpr char kTurboMajor = '3';
/// The lowest rate a display refreshes at, in Hz: `20.0`; a measure at or
/// below it is no display's.
constexpr double kLowestRate = 20.0;
/// The highest: `250.0`; a measure at or above it is no display's.
constexpr double kHighestRate = 250.0;
/// All of a share, in percent: `100.0`.
constexpr double kPercent = 100.0;
/// The machines each kind of ROM starts, by `RomKind`, in the approved
/// mockup's words (`desk.html`).
constexpr std::array<std::string_view, 4> kRomMachines{"NeXT Computer", "NeXTcube, NeXTstation, NeXTstation Color",
                                                       "Turbos and Color", "NeXTdimension"};
/// What is left out around a machine's name as Previous writes it for a
/// missing ROM: blanks, as its `"%s %s"` leaves one after a machine without
/// Color (`Dialog_CheckFiles` in `dialog.c`).
constexpr std::string_view kMachineNameBlanks = " ";

}  // namespace

std::string_view RomMachines(RomKind kind) { return At(std::span{kRomMachines}, static_cast<std::size_t>(kind)); }

bool RomStarts(RomKind kind, const next::Machine &machine) {
  // A Color that is no Turbo starts from a Turbo's ROM 3.x as well as from
  // the 68040's ROM 2.x it is set up with (`RomKindOf()`).
  const bool color_too = kind == RomKind::kTurbo && machine.color && !machine.turbo;
  return kind == RomKindOf(machine) || color_too;
}

RomKind RomKindOf(const next::Machine &machine) {
  if (machine.model == next::Model::Cube030) {
    return RomKind::k68030;
  }
  return machine.turbo ? RomKind::kTurbo : RomKind::k68040;
}

std::optional<RomKind> KindOfRom(std::string_view name, std::uint64_t bytes) {
  if (bytes == k68030RomBytes) {
    return RomKind::k68030;
  }
  if (bytes != k68040RomBytes) {
    return std::nullopt;
  }
  if (next::IsDimensionRomName(name)) {
    return RomKind::kDimension;
  }
  // The first major revision in the name decides: a 2 or a 3 before '.' or '_'.
  const auto revision = std::ranges::adjacent_find(name, [](char digit, char next) {
    return (digit == kTurboMajor || digit == k68040Major) && (next == '.' || next == '_');
  });
  if (revision != name.end()) {
    return *revision == kTurboMajor ? RomKind::kTurbo : RomKind::k68040;
  }
  return ContainsAnyCase(name, kTurboRevision) ? RomKind::kTurbo : RomKind::k68040;
}

void MissingRomReason(const MissingRom &missing, TextLine &out) {
  const std::string_view named = TrimmedText(missing.machine, kMachineNameBlanks);
  if (missing.path.empty()) {
    out << "The card holds no ROM for the " << named << '.';
  } else {
    out << "The " << named << "'s ROM " << missing.path << " is not on the card.";
  }
}

bool LaterRomName(std::string_view path, std::string_view other) {
  return BeforeAnyCase(other, path);
}

std::size_t CardPath(std::string_view root, std::string_view folder, std::string_view name, std::span<char> out) {
  const bool root_slash = root.ends_with(kSeparator);
  const std::size_t length = root.size() + (root_slash ? 0 : kSeparator.size()) + folder.size() +
                             (folder.empty() ? 0 : kSeparator.size()) + name.size();
  if (length >= out.size()) {
    return 0;
  }
  auto end = std::ranges::copy(root, out.begin()).out;
  if (!root_slash) {
    end = std::ranges::copy(kSeparator, end).out;
  }
  end = std::ranges::copy(folder, end).out;
  if (!folder.empty()) {
    end = std::ranges::copy(kSeparator, end).out;
  }
  std::ranges::copy(name, end);
  At(out, length) = '\0';
  return length;
}

void FramePacer::Shown(double now, double rate, std::optional<unsigned> refresh) {
  m_oShownAt = refresh;
  m_fNext += 1.0 / rate;
  if (now - m_fNext > kResyncSeconds || m_fNext - now > kResyncSeconds) {
    m_fNext = now + (1.0 / rate);
  }
}

bool PlausibleRefreshRate(double rate) {
  return rate > kLowestRate && rate < kHighestRate;
}

double RefreshRate(std::span<const double> times) {
  if (times.size() < 2) {
    return 0.0;
  }
  std::vector<double> gaps(times.size() - 1);
  std::ranges::transform(times.subspan(1), times, gaps.begin(), std::minus{});
  const auto middle = gaps.begin() + static_cast<std::ptrdiff_t>(gaps.size() / 2);
  std::ranges::nth_element(gaps, middle);
  return *middle > 0.0 ? 1.0 / *middle : 0.0;
}

double SpeedFactor(std::uint64_t cycles, double megahertz, std::uint64_t microseconds) {
  if (microseconds == 0 || megahertz <= 0.0) {
    return 1.0;
  }
  return static_cast<double>(cycles) / megahertz / static_cast<double>(microseconds);
}

std::uint64_t CyclesSince(std::uint64_t now, std::uint64_t before) {
  return now >= before ? now - before : now;
}

SpeedShares SharesBetween(const machine::SpeedReading &before, const machine::SpeedReading &after) {
  const std::uint64_t microseconds =
      after.uptime_microseconds > before.uptime_microseconds ? after.uptime_microseconds - before.uptime_microseconds : 0;
  SpeedShares shares;
  shares.next = SpeedFactor(CyclesSince(after.m68k_cycles, before.m68k_cycles), after.m68k_megahertz, microseconds);
  if (after.i860_cycles) {
    shares.i860 = SpeedFactor(CyclesSince(*after.i860_cycles, before.i860_cycles.value_or(0)), after.i860_megahertz, microseconds);
  }
  return shares;
}

int Percent(double share) {
  return static_cast<int>(std::lround(share * kPercent));
}

}  // namespace prvsly
