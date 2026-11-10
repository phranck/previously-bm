//
// koptions.h
//
// Stands in for Circle's `CKernelOptions` in the CPU throttle test,
// `tests/circle/cputhrottle_fan_pin_test.cpp`, with the three options the
// throttle reads from `cmdline.txt` (`lib/cputhrottle.cpp`), which the test
// sets.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_KOPTIONS_H_
#define PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_KOPTIONS_H_

#include <circle/cputhrottle.h>

/// @brief The value of `socmaxtemp` without the option, in degrees Celsius:
/// `60`, as Circle's `koptions.cpp` sets it.
constexpr unsigned kDefaultSoCMaxTemp = 60;

/// @brief Circle's kernel options, reduced to those the throttle reads.
class CKernelOptions {
 public:
  /// @brief The one set of options.
  /// @return The options every caller shares, made at the first call with
  /// the defaults below.
  static CKernelOptions *Get() {
    static CKernelOptions options;
    return &options;
  }

  /// @brief The CPU speed of `fast=true`.
  /// @return `CPUSpeedLow`, as without the option.
  TCPUSpeed GetCPUSpeed() const { return CPUSpeedLow; }

  /// @brief The SoC temperature the throttle holds.
  /// @return `kDefaultSoCMaxTemp`, as without `socmaxtemp`.
  unsigned GetSoCMaxTemp() const { return kDefaultSoCMaxTemp; }

  /// @brief The fan pin of `gpiofanpin=`.
  /// @return The pin the test set, `0` for none, as without the option.
  unsigned GetGPIOFanPin() const { return m_nGPIOFanPin; }

  /// @brief Sets the fan pin, as `gpiofanpin=` in `cmdline.txt` would.
  /// @param nPin The pin, `2` to `53`, or `0` for the option not set.
  void SetGPIOFanPin(unsigned nPin) { m_nGPIOFanPin = nPin; }

 private:
  /// The pin of `gpiofanpin=`; default `0`, the option not set.
  unsigned m_nGPIOFanPin = 0;
};

#endif  // PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_KOPTIONS_H_
