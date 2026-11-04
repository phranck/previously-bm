/**
 * @file scaler_kernels.hpp
 * @brief The HVS's scaling filter kernels, worked out from their
 *        definitions.
 *
 *  - Smooth: the Mitchell-Netravali cubic with B = C = 1/3 (D. P. Mitchell
 *    and A. N. Netravali, "Reconstruction Filters in Computer Graphics",
 *    SIGGRAPH 1988).
 *  - Sharp: a box one source pixel wide (nearest neighbour).
 *
 * A kernel is 32 signed 9-bit coefficients sampled at (i - 15.5) / 8
 * source pixels from the centre, symmetric, 256 standing for one; an
 * output pixel uses the four i = p, p + 8, p + 16, p + 24 for its phase p
 * (0 to 7), which are made to add up to 256. The HVS takes them as 11
 * words. `ListRegion::UploadKernels()` writes both kernels into the
 * kernel's part of display list memory as the HVS is taken over.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_SCALER_KERNELS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_SCALER_KERNELS_HPP_

#include "boards/raspberry-pi/display/hvs_fields.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace kms {

/** @brief The scaling filters. */
enum class Filter {
  /// Mitchell-Netravali: the kernel of a plane scaled smoothly, at a size
  /// that isn't a whole multiple of the view's height.
  Smooth,
  /// Nearest neighbour: the kernel of a plane scaled sharply.
  Sharp,
};

/// A kernel's coefficients: `32`, eight phases of four.
constexpr std::size_t kKernelTaps = 32;

/// A kernel's coefficients, sampled from the left, each `-256` to `255`.
using KernelTaps = std::array<int, kKernelTaps>;
/// A kernel as the HVS reads it from display list memory: `11` words.
using KernelPacked = std::array<std::uint32_t, hvs::KernelWords>;

/**
 * @brief A filter's kernel.
 * @param filter The filter.
 * @return Its 32 coefficients, symmetric, each phase's four adding up to
 *         `256`, or less where a tap capped at `255` has nowhere to pass
 *         the rest.
 */
KernelTaps KernelCoefficients(Filter filter);

/**
 * @brief A filter's kernel as the HVS reads it.
 * @param filter The filter.
 * @return Its 11 words: 3 coefficients of 9 bits a word, the centre
 *         coefficient twice in word 5, words 6 to 10 mirroring words 4 to
 *         0.
 */
KernelPacked KernelWords(Filter filter);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_SCALER_KERNELS_HPP_
