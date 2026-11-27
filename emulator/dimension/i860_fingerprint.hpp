/**
 * @file i860_fingerprint.hpp
 * @brief The values of the NeXTdimension's i860 that change while it has no
 *        effect, kept so that two moments can be compared.
 *
 * The core fills one in (`NdI860::Fingerprint()`), and the rest of an i860
 * that only waits compares the one after a batch with those after the
 * batches before (`i860_rest.hpp`). It holds the values themselves and no
 * digest of them, so two are equal exactly where the i860 is as it was.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_FINGERPRINT_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_FINGERPRINT_HPP_

#include <array>
#include <cstddef>
#include <cstdint>

namespace prvsly::dimension {

/** @brief What of an i860 changes while it has no effect: `NdI860::Fingerprint()` says which values these are and why no other is among them. */
struct I860Fingerprint {
  /// Where the program counter is in `words`: `0`.
  static constexpr std::size_t kPc = 0;
  /// Where `psr` is: `1`.
  static constexpr std::size_t kPsr = 1;
  /// Where `epsr` is: `2`.
  static constexpr std::size_t kEpsr = 2;
  /// Where `dirbase` is: `3`.
  static constexpr std::size_t kDirbase = 3;
  /// Where `fir` is: `4`.
  static constexpr std::size_t kFir = 4;
  /// Where the core's mode is: `5`. Its bits are the core's to choose.
  static constexpr std::size_t kMode = 5;
  /// Where the first integer register, `r0`, is: `6`. The others follow in their order.
  static constexpr std::size_t kFirstRegister = 6;
  /// The integer registers: `32`.
  static constexpr std::size_t kRegisters = 32;
  /// How many words there are: `38`.
  static constexpr std::size_t kWords = kFirstRegister + kRegisters;

  /// The values, each at its place; all `0` until the core fills them in.
  std::array<std::uint32_t, kWords> words{};

  /**
   * @brief Whether two fingerprints hold the same values.
   * @param one One fingerprint.
   * @param other The other.
   * @return `true` where every word is the same.
   */
  friend bool operator==(const I860Fingerprint &one, const I860Fingerprint &other) = default;
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_FINGERPRINT_HPP_
