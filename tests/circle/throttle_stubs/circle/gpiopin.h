//
// gpiopin.h
//
// Stands in for Circle's `CGPIOPin` in the CPU throttle test,
// `tests/circle/cputhrottle_fan_pin_test.cpp`, and the GPIO activity test,
// `boards/raspberry-pi/gpio/activity_test.cpp`. Each pin records its assignment,
// mode, level and writes, so the tests can tell which pin a component drives.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_GPIOPIN_H_
#define PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_GPIOPIN_H_

#include <circle/types.h>

#include <array>

/// @brief The GPIO pins, as Circle's `gpiopin.h` counts them: `54`, numbered
/// `0` to `53`.
#define GPIO_PINS 54

/// @brief The level of a pin, as Circle's `gpiopin.h` defines it: `0`.
#define LOW 0
/// @brief The level of a pin, as Circle's `gpiopin.h` defines it: `1`.
#define HIGH 1

/// @brief How a pin is used, with the first two of Circle's `TGPIOMode` in
/// Circle's order: `GPIOModeInput` and `GPIOModeOutput`, the two the throttle
/// sets.
enum TGPIOMode {
  /// The pin reads; the throttle sets it when it is destroyed.
  GPIOModeInput,
  /// The pin drives its level; the throttle sets it for a fan.
  GPIOModeOutput
};

/// @brief What happened to one pin.
struct TGPIOPinRecord {
  /// Whether the pin was assigned to a `CGPIOPin`; default `false`.
  bool assigned = false;
  /// The mode set last; default `GPIOModeInput`, as a pin is at reset.
  TGPIOMode mode = GPIOModeInput;
  /// The level written last, `LOW` or `HIGH`; default `LOW`.
  unsigned level = LOW;
  /// How many levels were written; default `0`.
  unsigned writes = 0;
};

/// @brief Circle's GPIO pin, which only records what it is told.
class CGPIOPin {
 public:
  /// @brief The records of all pins.
  /// @return One record a pin, indexed by pin number, each as its defaults
  /// until `Reset()` or a call below changes it.
  static std::array<TGPIOPinRecord, GPIO_PINS> &Records() {
    static std::array<TGPIOPinRecord, GPIO_PINS> records{};
    return records;
  }

  /// @brief Forgets what happened to every pin.
  static void Reset() { Records() = {}; }

  /// @brief Takes a pin and records that it was assigned.
  /// @param nPin The pin number, `0` to `GPIO_PINS` less one.
  void AssignPin(unsigned nPin) {
    m_nPin = nPin;
    Records().at(nPin).assigned = true;
  }

  /// @brief Records the mode of the pin.
  /// @param Mode The mode.
  /// @param bInitPin Whether Circle would also set the pin's default level
  ///        and pull; unused.
  void SetMode(TGPIOMode Mode, [[maybe_unused]] boolean bInitPin = TRUE) { Records().at(m_nPin).mode = Mode; }

  /// @brief Records a level written to the pin.
  /// @param nValue The level, `LOW` or `HIGH`.
  void Write(unsigned nValue) {
    Records().at(m_nPin).level = nValue;
    Records().at(m_nPin).writes++;
  }

 private:
  /// The pin `AssignPin()` took; default `0`.
  unsigned m_nPin = 0;
};

#endif  // PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_GPIOPIN_H_
