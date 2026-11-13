/**
 * @file state.cpp
 * @brief The dialog the NeXT is waiting in, whether the F12 menu shows, and
 *        the latest reading of the speed's counters: see `state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/state.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace prvsly::machine {

namespace {

/// How often the count of publications moves in one publication: `2`, once
/// as it begins and once as it ends, so the count is odd while one is under
/// way and divides by this otherwise.
constexpr std::uint64_t kStepsPerPublication = 2;
/// The count of publications before the first: `0`, which `LatestSpeed()`
/// reads as no reading.
constexpr std::uint64_t kNeverPublished = 0;
/// How often `LatestSpeed()` reads before it gives up: `64` times. A
/// publication is a few stores long, so a read that overlaps one finds the
/// next whole; only an emulator's thread that stopped in the middle of a
/// publication makes every one of them overlap it.
constexpr int kSpeedReadAttempts = 64;

/**
 * @brief The latest speed reading as the emulator's thread publishes it.
 *
 * Every field is an atomic of its own, so no read or write of one races
 * another. The count of publications around them tells a reader whether the
 * fields it read all come from one publication: it is read before and after
 * them, and only the same even count both times means none began in between.
 * Each field is stored with release after the odd count and loaded with
 * acquire before the second read of the count. So a reader that finds any
 * field of a publication under way also finds that publication's odd count,
 * or a later one, in its second read, and a reader whose first read finds a
 * publication's even end finds that publication's fields, or later ones.
 */
struct PublishedSpeed {
  /// The publications' count: `kNeverPublished` at the start, one more as a
  /// publication begins and one more as it ends, so odd while one is under
  /// way. It does not wrap in the machine's life, at 200 publications a
  /// second.
  std::atomic<std::uint64_t> sequence{kNeverPublished};
  /// `SpeedReading::uptime_microseconds` of the latest; `0` at the start.
  std::atomic<std::uint64_t> uptime_microseconds{0};
  /// `SpeedReading::m68k_cycles` of the latest; `0` at the start.
  std::atomic<std::uint64_t> m68k_cycles{0};
  /// `SpeedReading::m68k_megahertz` of the latest; `0` at the start.
  std::atomic<int> m68k_megahertz{0};
  /// Whether the latest's `SpeedReading::i860_cycles` holds a count: `false`
  /// at the start and while no NeXTdimension is active.
  std::atomic<bool> i860_active{false};
  /// That count where `i860_active` is `true`, `0` otherwise; `0` at the
  /// start.
  std::atomic<std::uint64_t> i860_cycles{0};
  /// `SpeedReading::i860_megahertz` of the latest; `0` at the start.
  std::atomic<int> i860_megahertz{0};
  /// `SpeedReading::i860_halted` of the latest; `false` at the start.
  std::atomic<bool> i860_halted{false};
  /// `SpeedReading::i860_faults`' counts of the latest, each at its index; all `0` at the start.
  std::array<std::atomic<std::uint64_t>, dimension::kI860FaultKinds> i860_fault_counts{};
  /// `SpeedReading::i860_faults`' last fault of the latest; `I860Fault::kNone` at the start.
  std::atomic<dimension::I860Fault> i860_last_fault{dimension::I860Fault::kNone};
  /// `SpeedReading::i860_faults`' last fault's address of the latest; `0` at the start.
  std::atomic<std::uint32_t> i860_last_fault_address{0};
};

/// The current dialog; the emulator's thread writes it and the admin reads it.
std::atomic<Dialog> s_Dialog{Dialog::Starting};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one live dialog, see above
/// Whether the F12 menu shows; the emulator's thread writes it and the admin
/// reads it. `false` at the start.
std::atomic<bool> s_MenuShown{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one F12 menu's, see above
/// The latest speed reading; the emulator's thread publishes it and the
/// admin reads it.
PublishedSpeed s_Speed;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one NeXT's, see above

}  // namespace

Dialog DialogOf(prvsly_start_disk disk) {
  switch (disk) {
    case PRVSLY_START_DISK_SCSI:
      return Dialog::NoStartDiskScsi;
    case PRVSLY_START_DISK_OPTICAL:
      return Dialog::NoStartDiskOptical;
    case PRVSLY_START_DISK_FLOPPY:
      return Dialog::NoStartDiskFloppy;
  }
  return Dialog::Stopped;
}

Dialog CurrentDialog() { return s_Dialog.load(std::memory_order_relaxed); }

void NoteStartDiskCheck() { SetDialog(Dialog::Starting); }

void SetDialog(Dialog dialog) { s_Dialog.store(dialog, std::memory_order_relaxed); }

std::string_view DialogName(Dialog dialog) {
  switch (dialog) {
    case Dialog::Starting:
      return "starting";
    case Dialog::None:
      return "none";
    case Dialog::NoStartDiskScsi:
      return "no_start_disk_scsi";
    case Dialog::NoStartDiskOptical:
      return "no_start_disk_optical";
    case Dialog::NoStartDiskFloppy:
      return "no_start_disk_floppy";
    case Dialog::SwitchedOff:
      return "switched_off";
    case Dialog::Halted:
      return "halted";
    case Dialog::Stopped:
      return "stopped";
  }
  return {};
}

void SetMenuShown(bool shown) { s_MenuShown.store(shown, std::memory_order_relaxed); }

bool MenuShown() { return s_MenuShown.load(std::memory_order_relaxed); }

void PublishSpeed(const SpeedReading &reading) {
  const std::uint64_t writing = s_Speed.sequence.load(std::memory_order_relaxed) + 1;
  s_Speed.sequence.store(writing, std::memory_order_relaxed);
  s_Speed.uptime_microseconds.store(reading.uptime_microseconds, std::memory_order_release);
  s_Speed.m68k_cycles.store(reading.m68k_cycles, std::memory_order_release);
  s_Speed.m68k_megahertz.store(reading.m68k_megahertz, std::memory_order_release);
  s_Speed.i860_active.store(reading.i860_cycles.has_value(), std::memory_order_release);
  s_Speed.i860_cycles.store(reading.i860_cycles.value_or(0), std::memory_order_release);
  s_Speed.i860_megahertz.store(reading.i860_megahertz, std::memory_order_release);
  s_Speed.i860_halted.store(reading.i860_halted, std::memory_order_release);
  for (std::size_t index = 0; index < dimension::kI860FaultKinds; ++index) {
    s_Speed.i860_fault_counts.at(index).store(reading.i860_faults.counts.at(index), std::memory_order_release);
  }
  s_Speed.i860_last_fault.store(reading.i860_faults.last, std::memory_order_release);
  s_Speed.i860_last_fault_address.store(reading.i860_faults.last_address, std::memory_order_release);
  s_Speed.sequence.store(writing + 1, std::memory_order_release);
}

std::optional<SpeedReading> LatestSpeed() {
  for (int attempt = 0; attempt < kSpeedReadAttempts; ++attempt) {
    const std::uint64_t before = s_Speed.sequence.load(std::memory_order_acquire);
    SpeedReading reading;
    reading.uptime_microseconds = s_Speed.uptime_microseconds.load(std::memory_order_acquire);
    reading.m68k_cycles = s_Speed.m68k_cycles.load(std::memory_order_acquire);
    reading.m68k_megahertz = s_Speed.m68k_megahertz.load(std::memory_order_acquire);
    const bool i860_active = s_Speed.i860_active.load(std::memory_order_acquire);
    const std::uint64_t i860_cycles = s_Speed.i860_cycles.load(std::memory_order_acquire);
    reading.i860_megahertz = s_Speed.i860_megahertz.load(std::memory_order_acquire);
    reading.i860_halted = s_Speed.i860_halted.load(std::memory_order_acquire);
    for (std::size_t index = 0; index < dimension::kI860FaultKinds; ++index) {
      reading.i860_faults.counts.at(index) = s_Speed.i860_fault_counts.at(index).load(std::memory_order_acquire);
    }
    reading.i860_faults.last = s_Speed.i860_last_fault.load(std::memory_order_acquire);
    reading.i860_faults.last_address = s_Speed.i860_last_fault_address.load(std::memory_order_acquire);
    const std::uint64_t after = s_Speed.sequence.load(std::memory_order_relaxed);
    if (before != after || before % kStepsPerPublication != 0) {
      continue;
    }
    if (before == kNeverPublished) {
      return std::nullopt;
    }
    if (i860_active) {
      reading.i860_cycles = i860_cycles;
    }
    return reading;
  }
  return std::nullopt;
}

}  // namespace prvsly::machine
