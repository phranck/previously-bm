/**
 * @file board_source.hpp
 * @brief What the admin asks of the board it runs on to tell how it is doing: its temperature, power and supply voltage, its memory, its card, how busy its cores are, what the emulator costs and which sound output plays.
 *
 * The board answers from its hardware (the Pi's firmware and counters), a test
 * or the desktop simulator from values it sets (`fixed_board.hpp`). A reading
 * the board cannot take is `std::nullopt` (or no cores), and the page draws
 * that as a gap rather than as a wrong number. Which board and what it is
 * called come from `Platform` and `prvsly_which_board()`, not from here.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_BOARD_SOURCE_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_BOARD_SOURCE_HPP_

#include "core/sound/sound_state.hpp"
#include "host/system.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::admin {

/**
 * The most cores the admin holds readings of: `4`, one for each of the
 * readings `LiveId::Core0` to `LiveId::Core3` of the Control Board. A board with
 * fewer reports fewer; the Pi's board layer checks at compile time that its
 * cores fit (`boards/raspberry-pi/admin/pi_board_source.cpp`).
 */
inline constexpr std::size_t kCoresMax = 4;

/// The per cent of a whole: `100`. A share of a core or of the card is written in per cent.
inline constexpr std::uint32_t kPercentOfAll = 100;

/// What the board holds in memory.
struct MemoryReading {
  std::uint32_t total_mb = 0;      ///< All the memory the program can use, in megabytes of `1024 * 1024` bytes; `0` by default.
  std::uint32_t available_mb = 0;  ///< What is left of it for new allocations, in the same megabytes; `0` by default.
};

/// What the card has room for.
struct DiskReading {
  std::uint32_t total_mb = 0;  ///< The card's size, in megabytes of `1024 * 1024` bytes; `0` by default, which is no card to speak of.
  std::uint32_t free_mb = 0;   ///< What is free on it, in the same megabytes; `0` by default.
};

/**
 * @brief The share of the card that is used, as `GET /api/pi`, the admin's
 *        notifications and the Control Board's Info panel give it.
 * @param disk The card.
 * @return The used share in per cent, from `0` to `kPercentOfAll`, rounded to
 *         a whole number (half up); `0` for a card of no size and for one with
 *         as much free as it holds, or more.
 */
[[nodiscard]] constexpr std::uint32_t UsedPercent(const DiskReading &disk) {
  if (disk.total_mb == 0) {
    return 0;
  }
  const std::uint64_t used = disk.free_mb >= disk.total_mb ? 0 : disk.total_mb - disk.free_mb;
  return static_cast<std::uint32_t>((used * kPercentOfAll + disk.total_mb / 2) / disk.total_mb);
}

/// How long one core has existed and how much of that it was busy. Both only grow.
struct CoreTime {
  double busy_seconds = 0.0;   ///< The seconds the core was not waiting for something to do, since the board started; `0` by default.
  double total_seconds = 0.0;  ///< The seconds since the board started, as the core's own reading saw them; `0` by default.
};

/// What running the emulator has cost.
struct EmulatorReading {
  double busy_seconds = 0.0;                  ///< The seconds of one core the emulator used, since it started; only grows; `0` by default.
  std::uint32_t uptime_seconds = 0;           ///< The seconds since the emulator started, whole; `0` by default.
  std::optional<std::uint32_t> memory_mb;     ///< The megabytes it holds, or none where the board cannot tell; none by default.
};

/** @brief The board under the admin. */
class BoardSource {
public:
  BoardSource() = default;
  BoardSource(const BoardSource &) = delete;
  BoardSource &operator=(const BoardSource &) = delete;
  BoardSource(BoardSource &&) = delete;
  BoardSource &operator=(BoardSource &&) = delete;
  virtual ~BoardSource() = default;

  /**
   * @brief Which board this is.
   * @return One of `prvsly_board`; `PRVSLY_BOARD_OTHER` for a board the page has no drawing of.
   */
  [[nodiscard]] virtual prvsly_board Board() const = 0;

  /**
   * @brief The clock the ARM runs at now.
   * @return Megahertz, as the Pi's firmware gives them to Circle's CPU throttle (`CCPUThrottle::GetClockRate()`); none where the board cannot read it, as in the desktop simulator.
   */
  [[nodiscard]] virtual std::optional<std::uint32_t> ArmMegahertz() const = 0;

  /**
   * @brief The chip's temperature.
   * @return Degrees Celsius, or none where the board cannot read it.
   */
  [[nodiscard]] virtual std::optional<double> TemperatureCelsius() const = 0;

  /**
   * @brief What the board has had to do about power and heat.
   * @return The firmware's bits as the Raspberry Pi documentation names them: bits `0` to `3` for now (under-voltage, frequency capped, throttled, temperature limit) and bits `16` to `19` for the same since the board started. None where the board cannot be asked.
   */
  [[nodiscard]] virtual std::optional<std::uint32_t> Throttled() const = 0;

  /**
   * @brief The voltage the board is supplied with.
   * @return Volts, as a Raspberry Pi 5's PMIC measures them (`supply_voltage.hpp`); none on a board that cannot measure it, such as the Pi 4.
   */
  [[nodiscard]] virtual std::optional<double> SupplyVolts() const = 0;

  /**
   * @brief The memory.
   * @return Its total and what is available, or none where the board cannot tell.
   */
  [[nodiscard]] virtual std::optional<MemoryReading> Memory() const = 0;

  /**
   * @brief The card.
   * @return Its size and what is free, or none where the board cannot tell.
   */
  [[nodiscard]] virtual std::optional<DiskReading> Disk() const = 0;

  /**
   * @brief How long each core has existed and been busy.
   * @param out Where the cores go, in the board's own order; at most `kCoresMax` of them are read.
   * @return How many cores were written, from `0` to the size of @p out; `0` where the board cannot tell.
   */
  [[nodiscard]] virtual std::size_t Cores(std::span<CoreTime> out) const = 0;

  /**
   * @brief What the emulator has cost.
   * @return Its reading, or none where it is not running.
   */
  [[nodiscard]] virtual std::optional<EmulatorReading> Emulator() const = 0;

  /**
   * @brief Which sound output plays.
   * @return The state the board keeps of it (`core/sound/sound_state.hpp`), whose output is none while nothing plays; none where the board has no sound of its own to tell.
   */
  [[nodiscard]] virtual std::optional<SoundState> Sound() const = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_BOARD_SOURCE_HPP_
