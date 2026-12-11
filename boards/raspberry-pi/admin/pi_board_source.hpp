/**
 * @file pi_board_source.hpp
 * @brief The Pi as the board under the admin: its firmware's ARM clock, temperature, power bits and supply voltage, its memory, its card, how busy its cores are, what the emulator costs and which sound output plays.
 *
 * Every reading comes from the hardware when it is asked for: the firmware's
 * mailbox for the ARM clock, the temperature, the power bits and the supply voltage, Circle's memory system for
 * the memory, FatFs for the card, the cores' meters
 * (`core/idle/core_meters.hpp`), which the cores keep as they wait, and the
 * emulator for the NeXT's RAM (`emulator/previous/machine/next_machine.h`).
 * The sound output playing is the state the kernel's sound keeps
 * (`Pi4Sound::State()`).
 *
 * The mailbox and FatFs wait, so the Control Board reads this board through an
 * `admin::CachedBoard` that the card core keeps current
 * (`boards/raspberry-pi/kernel/pi_kernel.hpp`); the admin asks it on core 0.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_BOARD_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_BOARD_SOURCE_HPP_

#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "boards/raspberry-pi/sound/sound_output.hpp"
#include "core/sound/sound_state.hpp"
#include "interface/admin-board/board_source.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly {

/** @brief The Pi, as the admin reads its state. */
class PiBoardSource final : public admin::BoardSource {
public:
  /**
   * @brief A source over the cores' meters and the sound.
   * @param meters What the cores keep as they wait; it outlives the source.
   * @param sound The Pi's sound; it outlives the source.
   */
  PiBoardSource(const PiCoreMeters &meters, Pi4Sound &sound) : m_pMeters(&meters), m_pSound(&sound) {}

  /**
   * @brief Which board this is.
   * @return `prvsly_which_board()`: the Pi 4 B, the Pi 5, the Compute Module 4 or 5, or `PRVSLY_BOARD_OTHER`.
   */
  [[nodiscard]] prvsly_board Board() const override;

  /**
   * @brief The ARM's clock now, which Circle's CPU throttle asks the firmware's mailbox for (`CCPUThrottle::GetClockRate()`).
   * @return Whole megahertz; none without the throttle and where the firmware does not answer.
   */
  [[nodiscard]] std::optional<std::uint32_t> ArmMegahertz() const override;

  /**
   * @brief The chip's temperature, from the firmware.
   * @return Degrees Celsius with the firmware's resolution of a thousandth; none if the firmware does not answer.
   */
  [[nodiscard]] std::optional<double> TemperatureCelsius() const override;

  /**
   * @brief What the firmware had to do about power and heat, from its mailbox.
   * @return The word of `PROPTAG_GET_THROTTLED`; none if the firmware does not answer.
   */
  [[nodiscard]] std::optional<std::uint32_t> Throttled() const override;

  /**
   * @brief The supply voltage, from the firmware's answer to `vcgencmd pmic_read_adc EXT5V_V` (`admin::kSupplyVoltageCommand`).
   * @return Volts as the Pi 5's PMIC measures them; none on a board without that PMIC, such as the Pi 4, whose firmware does not know the command, and none if the firmware does not answer.
   */
  [[nodiscard]] std::optional<double> SupplyVolts() const override;

  /**
   * @brief The memory.
   * @return Circle's memory size and what is free of its heap, in megabytes; the heap is what new allocations are taken from.
   */
  [[nodiscard]] std::optional<admin::MemoryReading> Memory() const override;

  /**
   * @brief The card.
   * @return Its size and its free space as FatFs counts them, in megabytes; none if FatFs cannot count.
   */
  [[nodiscard]] std::optional<admin::DiskReading> Disk() const override;

  /**
   * @brief How long each core has existed and been busy.
   * @param out Where the cores go, core 0 first.
   * @return As many cores as @p out has room for, at most `kPiCores`.
   */
  [[nodiscard]] std::size_t Cores(std::span<admin::CoreTime> out) const override;

  /**
   * @brief What the emulator has cost.
   * @return The seconds core 1 was busy and the seconds since the emulator began; none before it begins. Its memory is the NeXT's RAM Previous allocated, in megabytes (`prvsly_next_ram_megabytes()`), without the video memory and the ROM; none while Previous holds none.
   */
  [[nodiscard]] std::optional<admin::EmulatorReading> Emulator() const override;

  /**
   * @brief Which sound output plays, from the sound's state; the admin's task asks on core 1 (`Pi4Sound::State()`).
   * @return The output playing and its name; no output and no name while nothing plays. Never none, since the Pi has a sound of its own.
   */
  [[nodiscard]] std::optional<SoundState> Sound() const override;

private:
  const PiCoreMeters *m_pMeters;  ///< What the cores keep as they wait; never null.
  Pi4Sound *m_pSound = nullptr;   ///< The Pi's sound, whose state `Sound()` reads; `nullptr` only before the constructor sets it.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_BOARD_SOURCE_HPP_
