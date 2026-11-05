/**
 * @file core_meters.hpp
 * @brief What each of a board's cores has done with its time, and what the emulator on core 1 has cost since it began.
 *
 * Every core keeps an `IdleMeter`: it says when it begins and ends a wait, and
 * any core asks how much of the time since the start the core was not
 * waiting. A wait for an interrupt ends when the interrupt is taken, so an
 * interrupt's handler is busy time (`AwaitInterrupt()`). The emulator runs on
 * core 1 (`kEmulatorCore`), so what it cost is
 * that core's busy time since the emulator began. Time is a count of ticks of
 * one clock, in whatever unit the caller keeps, and a call from outside the
 * cores' range changes and reads nothing. How many cores there are is the
 * board's to say, as `core/` knows no hardware: the Pi's is Circle's `CORES`
 * (`PiCoreMeters` in `boards/raspberry-pi/circle/pi_cores.hpp`). Pure, so
 * `core_meters_test.cpp` tests it on the host with any count.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_IDLE_CORE_METERS_HPP_
#define PRVSLY_CORE_IDLE_CORE_METERS_HPP_

#include "core/idle/idle_meter.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly {

/// The core that starts the Pi and then looks after USB, the power button and core 1's watch: `0`.
inline constexpr std::size_t kKernelCore = 0;

/// The core that runs the emulator: `1`. Every other core takes jobs from the board's work queue.
inline constexpr std::size_t kEmulatorCore = 1;

/** @brief What the emulator has cost since it began, in ticks. */
struct EmulatorTicks {
  std::uint64_t busy = 0;    ///< The ticks core 1 was not waiting since the emulator began; `0` by default.
  std::uint64_t uptime = 0;  ///< The ticks since the emulator began; `0` by default.
};

/**
 * @brief The time of a board's cores, kept by each core and read by any.
 * @tparam Cores How many cores the board has, its kernel's (`kKernelCore`) and
 *         its emulator's (`kEmulatorCore`) among them, so at least `2`.
 */
template <std::size_t Cores>
class CoreMeters {
  static_assert(Cores > kEmulatorCore, "a board has the kernel's core and the emulator's");

public:
  /**
   * @brief The core itself: it begins to wait.
   * @param core The core, from `0` to `Cores - 1`; any other changes nothing.
   * @param now The clock's ticks at this moment.
   */
  void BeginIdle(std::size_t core, std::uint64_t now) {
    if (core < Cores) {
      m_Idle.at(core).BeginIdle(now);
    }
  }

  /**
   * @brief The core itself: it stops waiting.
   * @param core The core, from `0` to `Cores - 1`; any other changes nothing.
   * @param now The clock's ticks at this moment.
   */
  void EndIdle(std::size_t core, std::uint64_t now) {
    if (core < Cores) {
      m_Idle.at(core).EndIdle(now);
    }
  }

  /**
   * @brief The core itself: waits for an interrupt and then takes it, and only the wait is idle time.
   *
   * The interrupts are masked first, and the core waits with them masked, which a wait for an interrupt allows: it
   * ends once an interrupt is pending, masked or not (Linux enters `wfi` so, `kernel/sched/idle.c`). The wait then
   * ends before the interrupt is taken, and the time its handler runs after `take_interrupts` is busy time. Masking
   * before the wait begins keeps out of the idle time a handler that would otherwise run between the beginning of the
   * wait and `wait_for_interrupt`.
   *
   * @tparam NowFunction A callable taking nothing and returning `std::uint64_t`.
   * @tparam MaskFunction A callable taking and returning nothing.
   * @tparam WaitFunction A callable taking and returning nothing.
   * @tparam TakeFunction A callable taking and returning nothing.
   * @param core The core, from `0` to `Cores - 1`; any other still waits and takes its interrupt, and no core's time changes.
   * @param now Called with no arguments, returns the clock's ticks at that moment as `BeginIdle()` takes them.
   * @param mask_interrupts Called first: masks the core's interrupts, so none is taken until `take_interrupts`.
   * @param wait_for_interrupt Called second, between the beginning and the end of the wait: returns once an interrupt is pending.
   * @param take_interrupts Called last, after the wait has ended: unmasks the interrupts, and a pending one's handler runs.
   */
  template <typename NowFunction, typename MaskFunction, typename WaitFunction, typename TakeFunction>
  void AwaitInterrupt(std::size_t core, NowFunction now, MaskFunction mask_interrupts, WaitFunction wait_for_interrupt, TakeFunction take_interrupts) {
    mask_interrupts();
    BeginIdle(core, now());
    wait_for_interrupt();
    EndIdle(core, now());
    take_interrupts();
  }

  /**
   * @brief Any core: how long a core was not waiting since the clock started.
   * @param core The core, from `0` to `Cores - 1`.
   * @param now The clock's ticks at the moment asked about.
   * @return The ticks from `0` up to @p now; `0` for a core out of range.
   */
  [[nodiscard]] std::uint64_t BusyAt(std::size_t core, std::uint64_t now) const {
    if (core >= Cores) {
      return 0;
    }
    const std::uint64_t idle = m_Idle.at(core).IdleAt(now);
    return idle < now ? now - idle : 0;
  }

  /**
   * @brief Core 1: the emulator begins; called once, and a second call changes nothing.
   * @param now The clock's ticks at this moment.
   */
  void StartEmulator(std::uint64_t now) {
    if (m_bEmulatorStarted.load(std::memory_order_acquire)) {
      return;
    }
    m_EmulatorStart = now;
    m_EmulatorBusyAtStart = BusyAt(kEmulatorCore, now);
    m_bEmulatorStarted.store(true, std::memory_order_release);
  }

  /**
   * @brief Any core: what the emulator has cost.
   * @param now The clock's ticks at the moment asked about.
   * @return The ticks core 1 was busy and the ticks since the emulator began; none before `StartEmulator()`.
   */
  [[nodiscard]] std::optional<EmulatorTicks> Emulator(std::uint64_t now) const {
    if (!m_bEmulatorStarted.load(std::memory_order_acquire)) {
      return std::nullopt;
    }
    const std::uint64_t busy = BusyAt(kEmulatorCore, now);
    return EmulatorTicks{.busy = busy > m_EmulatorBusyAtStart ? busy - m_EmulatorBusyAtStart : 0, .uptime = now > m_EmulatorStart ? now - m_EmulatorStart : 0};
  }

private:
  std::array<IdleMeter, Cores> m_Idle;                 ///< One meter for each core, kept by the core itself.
  std::atomic<bool> m_bEmulatorStarted{false};         ///< Whether the emulator began; `false` at the start.
  std::uint64_t m_EmulatorStart = 0;                   ///< The clock's ticks when it began; `0` until then. Written once, before `m_bEmulatorStarted`.
  std::uint64_t m_EmulatorBusyAtStart = 0;             ///< Core 1's busy ticks when it began; `0` until then. Written once, before `m_bEmulatorStarted`.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_IDLE_CORE_METERS_HPP_
