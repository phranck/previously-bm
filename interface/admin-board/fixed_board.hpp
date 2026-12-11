/**
 * @file fixed_board.hpp
 * @brief A board for tests and the desktop simulator: its readings are set, not read.
 *
 * It starts as a Pi 5 at rest with its card and memory in plausible shape, so
 * the simulator's admin answers like a board that is doing well. A test sets
 * what it needs, or takes a reading away with `std::nullopt`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_FIXED_BOARD_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_FIXED_BOARD_HPP_

#include "core/sound/sound_state.hpp"
#include "interface/admin-board/board_source.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::admin {

/** @brief A board whose readings are set. */
class FixedBoard final : public BoardSource {
public:
  /**
   * @brief Which board this is.
   * @return What `SetBoard()` set; `PRVSLY_BOARD_PI5` by default.
   */
  [[nodiscard]] prvsly_board Board() const override { return m_Board; }

  /**
   * @brief The ARM's clock.
   * @return What `SetArmMegahertz()` set; none by default, so the desktop simulator's Control Board shows `n/a` for it.
   */
  [[nodiscard]] std::optional<std::uint32_t> ArmMegahertz() const override { return m_ArmMegahertz; }

  /**
   * @brief The chip's temperature.
   * @return What `SetTemperature()` set; `kQuietTemperature` by default.
   */
  [[nodiscard]] std::optional<double> TemperatureCelsius() const override { return m_Temperature; }

  /**
   * @brief What the board had to do about power and heat.
   * @return What `SetThrottled()` set; `0`, nothing at all, by default.
   */
  [[nodiscard]] std::optional<std::uint32_t> Throttled() const override { return m_Throttled; }

  /**
   * @brief The supply voltage.
   * @return What `SetSupplyVolts()` set; `kQuietSupplyVolts` by default.
   */
  [[nodiscard]] std::optional<double> SupplyVolts() const override { return m_SupplyVolts; }

  /**
   * @brief The memory.
   * @return What `SetMemory()` set; `kQuietMemory` by default.
   */
  [[nodiscard]] std::optional<MemoryReading> Memory() const override { return m_Memory; }

  /**
   * @brief The card.
   * @return What `SetDisk()` set; `kQuietDisk` by default.
   */
  [[nodiscard]] std::optional<DiskReading> Disk() const override { return m_Disk; }

  /**
   * @brief The cores.
   * @param out Where they go.
   * @return The cores `SetCores()` set, as many as fit @p out; none by default.
   */
  [[nodiscard]] std::size_t Cores(std::span<CoreTime> out) const override {
    const std::size_t count = std::min(out.size(), m_nCores);
    std::copy_n(m_Cores.begin(), count, out.begin());
    return count;
  }

  /**
   * @brief The emulator.
   * @return What `SetEmulator()` set; none by default.
   */
  [[nodiscard]] std::optional<EmulatorReading> Emulator() const override { return m_Emulator; }

  /**
   * @brief The sound output playing.
   * @return What `SetSound()` set; none by default, which the status gives as `null`.
   */
  [[nodiscard]] std::optional<SoundState> Sound() const override { return m_Sound; }

  /** @brief Sets which board this is. @param board One of `prvsly_board`. */
  void SetBoard(prvsly_board board) { m_Board = board; }

  /** @brief Sets the ARM's clock. @param megahertz Megahertz, or none for a board that cannot read it. */
  void SetArmMegahertz(std::optional<std::uint32_t> megahertz) { m_ArmMegahertz = megahertz; }

  /** @brief Sets the temperature. @param celsius Degrees Celsius, or none for a board that cannot read it. */
  void SetTemperature(std::optional<double> celsius) { m_Temperature = celsius; }

  /** @brief Sets the power and heat bits. @param bits The firmware's bits (see `BoardSource::Throttled()`), or none. */
  void SetThrottled(std::optional<std::uint32_t> bits) { m_Throttled = bits; }

  /** @brief Sets the supply voltage. @param volts Volts, or none for a board that cannot measure it, such as the Pi 4. */
  void SetSupplyVolts(std::optional<double> volts) { m_SupplyVolts = volts; }

  /** @brief Sets the memory. @param memory Its total and what is available, or none. */
  void SetMemory(std::optional<MemoryReading> memory) { m_Memory = memory; }

  /** @brief Sets the card. @param disk Its size and what is free, or none. */
  void SetDisk(std::optional<DiskReading> disk) { m_Disk = disk; }

  /**
   * @brief Sets the cores.
   * @param cores Their times in the board's order; the first `kCoresMax` are kept, none leaves the board unable to tell.
   */
  void SetCores(std::span<const CoreTime> cores) {
    m_nCores = std::min(cores.size(), m_Cores.size());
    std::copy_n(cores.begin(), m_nCores, m_Cores.begin());
  }

  /** @brief Sets the emulator. @param emulator Its reading, or none for an emulator that is not running. */
  void SetEmulator(std::optional<EmulatorReading> emulator) { m_Emulator = emulator; }

  /** @brief Sets the sound output playing. @param sound Its state, whose output is none while nothing plays, or none for a board with no sound to tell. */
  void SetSound(const std::optional<SoundState> &sound) { m_Sound = sound; }

private:
  static constexpr double kQuietTemperature = 52.1;  ///< The temperature of a quiet board: `52.1` degrees Celsius.
  static constexpr double kQuietSupplyVolts = 5.06;  ///< The supply of a quiet Pi 5: `5.06` volts.
  static constexpr std::uint32_t kQuietTotalMb = 8192;       ///< The memory of the quiet board: `8192` megabytes.
  static constexpr std::uint32_t kQuietAvailableMb = 7000;   ///< What is available of it: `7000` megabytes.
  static constexpr std::uint32_t kQuietCardMb = 30000;       ///< The size of its card: `30000` megabytes.
  static constexpr std::uint32_t kQuietCardFreeMb = 20000;   ///< What is free on it: `20000` megabytes.
  static constexpr MemoryReading kQuietMemory{.total_mb = kQuietTotalMb, .available_mb = kQuietAvailableMb};  ///< The quiet board's memory.
  static constexpr DiskReading kQuietDisk{.total_mb = kQuietCardMb, .free_mb = kQuietCardFreeMb};            ///< The quiet board's card.

  prvsly_board m_Board = PRVSLY_BOARD_PI5;                         ///< Which board; a Pi 5 by default.
  std::optional<std::uint32_t> m_ArmMegahertz;                     ///< The ARM's clock; none by default.
  std::optional<double> m_Temperature = kQuietTemperature;         ///< The temperature; `kQuietTemperature` by default.
  std::optional<std::uint32_t> m_Throttled = 0;                    ///< The power and heat bits; `0` by default.
  std::optional<double> m_SupplyVolts = kQuietSupplyVolts;         ///< The supply voltage; `kQuietSupplyVolts` by default.
  std::optional<MemoryReading> m_Memory = kQuietMemory;            ///< The memory; `kQuietMemory` by default.
  std::optional<DiskReading> m_Disk = kQuietDisk;                  ///< The card; `kQuietDisk` by default.
  std::array<CoreTime, kCoresMax> m_Cores{};                       ///< The cores' times; all `0` by default.
  std::size_t m_nCores = 0;                                        ///< How many of them are set; `0` by default.
  std::optional<EmulatorReading> m_Emulator;                       ///< The emulator; none by default.
  std::optional<SoundState> m_Sound;                               ///< The sound output playing; none by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_FIXED_BOARD_HPP_
