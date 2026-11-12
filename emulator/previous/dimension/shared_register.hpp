/**
 * @file shared_register.hpp
 * @brief Atomic access to the NeXTdimension's registers that the 68040's core
 *        and the i860's core both change.
 *
 * Where the i860 runs on the machine's spare core (`i860.hpp`), the 68040 on
 * the emulator's core and the i860 on its own reach the board's registers at
 * the same time. A register that both change by reading it, changing bits and
 * writing it back loses whatever the other core wrote in between, so each such
 * change is one atomic step here, and each whole write one atomic store. The
 * patches to Previous's `dimension/nd_devs.cpp` and `dimension/nd_nbic.cpp`
 * (`patches/previous/nd_shared_registers.diff`) call these for the memory
 * controller's `csr0` and the NBIC's `intstatus` and `remInter`. On one core
 * each call gives the value the plain operation it replaces gives.
 *
 * The calls take a register as Previous declares it, `volatile` included, as
 * `NBIC::remInter` is (`nd_nbic.hpp`). `std::atomic_ref` refers to no
 * `volatile` object before C++26, so these use the compiler's `__atomic`
 * built-ins, which GCC and clang both have, take `volatile` objects, and
 * compile to the instructions `std::atomic` compiles to. Every access is
 * sequentially consistent, as Previous's `host_atomic_*` calls are
 * (`emulator/previous/host/host_calls.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_DIMENSION_SHARED_REGISTER_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_DIMENSION_SHARED_REGISTER_HPP_

#include <concepts>
#include <type_traits>

namespace prvsly::dimension {

/**
 * @brief A register both cores change: an unsigned integer of a size the
 *        machine reads and writes in one atomic step, `volatile` or not.
 */
template <typename Register>
concept SharedRegister = std::unsigned_integral<std::remove_cv_t<Register>> && !std::is_const_v<Register> &&
                         __atomic_always_lock_free(sizeof(Register), nullptr);

/// The value a `SharedRegister` holds: `Register` without `volatile`.
template <typename Register>
using RegisterValue = std::remove_cv_t<Register>;

/**
 * @brief Reads a register in one atomic step.
 * @param reg The register.
 * @return What it holds.
 */
template <SharedRegister Register>
[[nodiscard]] inline RegisterValue<Register> LoadRegister(Register &reg) {
  return __atomic_load_n(&reg, __ATOMIC_SEQ_CST);
}

/**
 * @brief Writes a register whole in one atomic store, as `reg = value` does on
 *        one core.
 * @param reg The register.
 * @param value What it becomes, every bit of it.
 */
template <SharedRegister Register>
inline void StoreRegister(Register &reg, RegisterValue<Register> value) {
  __atomic_store_n(&reg, value, __ATOMIC_SEQ_CST);
}

/**
 * @brief Sets bits of a register in one atomic step, as `reg |= bits` does on
 *        one core; the other bits stay as they are.
 * @param reg The register.
 * @param bits The bits that become `1`; `0` changes nothing.
 * @return What the register held before.
 */
template <SharedRegister Register>
inline RegisterValue<Register> SetRegisterBits(Register &reg, RegisterValue<Register> bits) {
  return __atomic_fetch_or(&reg, bits, __ATOMIC_SEQ_CST);
}

/**
 * @brief Clears bits of a register in one atomic step, as `reg &= ~bits` does
 *        on one core; the other bits stay as they are.
 * @param reg The register.
 * @param bits The bits that become `0`; `0` changes nothing.
 * @return What the register held before.
 */
template <SharedRegister Register>
inline RegisterValue<Register> ClearRegisterBits(Register &reg, RegisterValue<Register> bits) {
  return __atomic_fetch_and(&reg, static_cast<RegisterValue<Register>>(~bits), __ATOMIC_SEQ_CST);
}

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_PREVIOUS_DIMENSION_SHARED_REGISTER_HPP_
