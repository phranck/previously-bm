/**
 * @file ppf.cpp
 * @brief The polyphase filter's words: see `ppf.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/ppf.hpp"

#include "boards/raspberry-pi/display/hvs_fields.hpp"

#include <algorithm>

namespace kms {

namespace {

// The PPF shrinks to no less than 2/3.
/// The shrink limit's numerator: `2`. `ScalingFor()` takes a screen size of
/// at least 2/3 of the source's as the PPF's.
constexpr unsigned kShrinkLimitNumerator = 2;
constexpr unsigned kShrinkLimitDenominator = 3;  ///< The limit's denominator: `3`.

/// The step's fraction bits: `16`, so the step is 16.16 fixed point.
constexpr unsigned kPpfFractionBits = 16;
/// The step's bit an even step leaves clear: bit `0`, `1`, for
/// `PpfStep::Even`.
constexpr std::uint32_t kPpfStepLowBit = 1;
/// Half a pixel, in the phase's 1/64ths: `32`, the half pixel taken off the
/// initial phase.
constexpr auto kHalfPixelPhase = static_cast<std::int32_t>(1U << (hvs::PhaseBits - 1));
/// A whole pixel, in the phase's 1/64ths: `64`; the phase stays below it,
/// at most `63`.
constexpr auto kPhaseLimit = static_cast<std::int32_t>(1U << hvs::PhaseBits);

}  // namespace

Scaling ScalingFor(unsigned src, unsigned dst) {
  if (src == dst) {
    return Scaling::None;
  }
  if (kShrinkLimitDenominator * dst >= kShrinkLimitNumerator * src) {
    return Scaling::Ppf;
  }
  return Scaling::Unsupported;
}

std::uint32_t ScalingMode(Scaling horizontal, Scaling vertical) {
  if (horizontal == Scaling::Ppf && vertical == Scaling::Ppf) {
    return hvs::SclPpfBoth;
  }
  if (horizontal == Scaling::Ppf) {
    return hvs::SclPpfHorizontal;
  }
  if (vertical == Scaling::Ppf) {
    return hvs::SclPpfVertical;
  }
  return 0;
}

std::uint32_t PpfWord(const PpfScale &scale) {
  const std::uint64_t source = std::uint64_t{scale.src} << kPpfFractionBits;
  auto step = static_cast<std::uint32_t>(source / scale.dst);
  if (scale.step == PpfStep::Even) {
    step &= ~kPpfStepLowBit;
  }
  // Not negative: the step is rounded down.
  const std::uint64_t error = source - std::uint64_t{scale.dst} * step;
  const unsigned to_phase = kPpfFractionBits - hvs::PhaseBits;
  const auto half_step = static_cast<std::int32_t>((step >> to_phase) >> 1U);
  const auto half_error = static_cast<std::int32_t>((error >> to_phase) >> 1U);
  const std::int32_t phase = std::min(half_step + half_error - kHalfPixelPhase, kPhaseLimit - 1);
  return (scale.nearest ? hvs::PpfNoInterpolation : 0) | hvs::PpfAgc | Put(hvs::PpfScale, step) |
         Put(hvs::PpfPhase, static_cast<std::uint32_t>(phase));
}

}  // namespace kms
