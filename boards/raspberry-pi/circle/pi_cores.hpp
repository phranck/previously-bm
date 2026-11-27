/**
 * @file pi_cores.hpp
 * @brief How many cores the Pi has, as Circle starts them, and the meters
 *        that keep their time.
 *
 * Circle's count is a constant of its build, `CORES` in
 * `include/circle/memorymap64.h`, which `include/circle/sysconfig.h`
 * includes. `core/` knows no hardware, so the Pi passes the count into the
 * cores' meters here (`core/idle/core_meters.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PI_CORES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PI_CORES_HPP_

#include "core/idle/core_meters.hpp"

#include <circle/sysconfig.h>

#include <cstddef>

namespace prvsly {

/// How many cores the Pi has: Circle's `CORES`, `4` on the Pi 4 and the Pi 5.
/// The kernel takes core 0 (`kKernelCore`), the emulator core 1
/// (`kEmulatorCore`), and every other one is a worker (`Workers` in
/// `workers.hpp`).
inline constexpr std::size_t kPiCores = CORES;

/// The core that runs the one function the emulator gives a spare core
/// (`host/spare_core.h`), the NeXTdimension's i860: `2`. It is a worker
/// while it has no function.
inline constexpr std::size_t kSpareCore = 2;

static_assert(kSpareCore < kPiCores && kSpareCore != kKernelCore && kSpareCore != kEmulatorCore,
              "the spare core is one Circle starts, and neither the kernel's nor the emulator's");

/// The core that runs core 0's calls into the card's file system once the
/// emulator runs (`card_core_call.hpp`): `3`. It is a worker like core 2
/// between them, and none of its jobs keeps it from the next call for long.
inline constexpr std::size_t kCardCore = 3;

static_assert(kCardCore < kPiCores && kCardCore != kKernelCore && kCardCore != kEmulatorCore &&
                  kCardCore != kSpareCore,
              "the card's core is one Circle starts, and neither the kernel's, the emulator's nor the spare one");

/// The meters of the Pi's cores, one for each of `kPiCores`.
using PiCoreMeters = CoreMeters<kPiCores>;

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PI_CORES_HPP_
