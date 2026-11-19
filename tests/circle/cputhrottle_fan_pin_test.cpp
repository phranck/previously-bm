/**
 * @file cputhrottle_fan_pin_test.cpp
 * @brief Checks that an application can name the fan pin of Circle's
 *        `CCPUThrottle`, that the throttle switches that fan by the SoC's
 *        temperature, and that it ignores and logs a pin outside the range
 *        `gpiofanpin=` takes.
 *
 * The test builds Circle's real `lib/cputhrottle.cpp` as a Raspberry Pi 5
 * build (`RASPPI=5`), with stand-ins for the timer, the GPIO pins and the
 * kernel options (`tests/circle/throttle_stubs/`). The firmware is this
 * file's `CBcmPropertyTags::GetTag()`, which answers from `g_Firmware`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <circle/bcmpropertytags.h>
#include <circle/cputhrottle.h>
#include <circle/gpiopin.h>
#include <circle/koptions.h>
#include <circle/logger.h>
#include <circle/timer.h>

#include <string>

namespace {

/// The pin of the Raspberry Pi 5's fan connector, as Circle's
/// `doc/cmdline.txt` names it for `gpiofanpin`: `45`, which drives the fan
/// at `LOW`.
constexpr unsigned kPi5FanPin = 45;
/// A pin of the 40-pin header that a case fan can hang on: `18`, which
/// drives the fan at `HIGH`.
constexpr unsigned kHeaderFanPin = 18;
/// The pin below the range `gpiofanpin=` takes, 2 to 53: `1`.
constexpr unsigned kPinBelowRange = 1;
/// The pin above that range: `GPIO_PINS`, `54`, which Circle maps to a
/// virtual pin.
constexpr unsigned kPinAboveRange = GPIO_PINS;
/// The lowest clock the firmware reports, in Hz: `1500000000`.
constexpr unsigned kMinClockHz = 1500000000;
/// The highest clock the firmware reports, in Hz: `2400000000`.
constexpr unsigned kMaxClockHz = 2400000000;
/// The firmware's own temperature limit, in thousandths of a degree Celsius:
/// `85000`.
constexpr unsigned kMaxTemperature = 85000;
/// A temperature above the default limit of 60 degrees Celsius, in
/// thousandths of a degree: `61000`. The fan goes on above `60000`.
constexpr unsigned kHot = 61000;
/// A temperature between the limit and 5 degrees below it: `57000`. The fan
/// stays as it is.
constexpr unsigned kWarm = 57000;
/// A temperature more than 5 degrees below the limit: `54000`. The fan goes
/// off below `55000`.
constexpr unsigned kCool = 54000;
/// The time between two actions of `CCPUThrottle::Update()`, in clock
/// ticks: `4` seconds, as `lib/cputhrottle.cpp` waits.
constexpr unsigned kUpdateTicks = 4 * CLOCKHZ;

/** @brief What the stand-in firmware answers and what it was asked to do. */
struct TFirmware {
  /// The SoC's temperature, in thousandths of a degree Celsius; default
  /// `kWarm`.
  unsigned temperature = kWarm;
  /// The ARM clock, in Hz, which `PROPTAG_SET_CLOCK_RATE` changes; default
  /// `kMinClockHz`.
  unsigned clock = kMinClockHz;
  /// How often `PROPTAG_SET_CLOCK_RATE` was asked for; default `0`.
  unsigned clock_sets = 0;
};

/// The stand-in firmware, which `CBcmPropertyTags::GetTag()` reads and
/// writes; reset at the start of each case.
TFirmware g_Firmware;

/**
 * @brief Starts a case: forgets the pins, the firmware's state and the
 *        option, and sets the clock to `0`.
 * @param nCmdlineFanPin The pin of `gpiofanpin=` in `cmdline.txt`, or `0`
 *        for the option not set.
 */
void StartCase(unsigned nCmdlineFanPin) {
  CGPIOPin::Reset();
  g_Firmware = {};
  CKernelOptions::Get()->SetGPIOFanPin(nCmdlineFanPin);
  CTimer::SetClockTicks(0);
}

/**
 * @brief Moves the clock on by the time `Update()` waits, sets the
 *        temperature and calls `Update()`.
 * @param throttle The throttle under test.
 * @param nTemperature The temperature the firmware reports from now on, in
 *        thousandths of a degree Celsius.
 * @return What `Update()` returned.
 */
bool UpdateAt(CCPUThrottle &throttle, unsigned nTemperature) {
  g_Firmware.temperature = nTemperature;
  CTimer::SetClockTicks(CTimer::GetClockTicks() + kUpdateTicks);
  return throttle.Update();
}

/**
 * @brief The pin the application names drives the fan when `cmdline.txt`
 *        names none, on at the start and then by the temperature, with 5
 *        degrees between on and off, and the CPU clock is not throttled.
 */
void TestTheApplicationNamesTheFanPin() {
  constexpr const char *kName = "application fan pin";
  StartCase(0);
  {
    CCPUThrottle throttle(CPUSpeedMaximum, kPi5FanPin);
    const TGPIOPinRecord &fan = CGPIOPin::Records().at(kPi5FanPin);
    prvsly::test::Check(fan.assigned && fan.mode == GPIOModeOutput, kName, "pin 45 drives the fan");
    prvsly::test::Check(fan.level == LOW, kName, "the fan is on at the start (pin 45 is active low)");
    const unsigned clock_sets = g_Firmware.clock_sets;

    prvsly::test::Check(UpdateAt(throttle, kCool) && fan.level == HIGH, kName, "the fan goes off below 55 C");
    prvsly::test::Check(UpdateAt(throttle, kWarm) && fan.level == HIGH, kName, "the fan stays off at 57 C");
    prvsly::test::Check(UpdateAt(throttle, kHot) && fan.level == LOW, kName, "the fan goes on above 60 C");
    prvsly::test::Check(UpdateAt(throttle, kWarm) && fan.level == LOW, kName, "the fan stays on at 57 C");
    prvsly::test::Check(g_Firmware.clock_sets == clock_sets && g_Firmware.clock == kMaxClockHz, kName,
                        "the CPU clock stays at its maximum");
  }
  prvsly::test::Check(CGPIOPin::Records().at(kPi5FanPin).mode == GPIOModeInput, kName,
                      "the destructor leaves pin 45 an input");
}

/** @brief `gpiofanpin=` in `cmdline.txt` wins over the pin the application names. */
void TestTheCmdlineOptionWins() {
  constexpr const char *kName = "cmdline fan pin";
  StartCase(kHeaderFanPin);
  CCPUThrottle throttle(CPUSpeedMaximum, kPi5FanPin);
  const TGPIOPinRecord &fan = CGPIOPin::Records().at(kHeaderFanPin);
  prvsly::test::Check(fan.assigned && fan.mode == GPIOModeOutput && fan.level == HIGH, kName,
                      "pin 18 drives the fan, on at HIGH");
  prvsly::test::Check(!CGPIOPin::Records().at(kPi5FanPin).assigned, kName, "pin 45 is left alone");
  prvsly::test::Check(UpdateAt(throttle, kCool) && fan.level == LOW, kName, "the fan goes off below 55 C");
}

/** @brief Without a pin from either, no pin is touched and the CPU clock is throttled as before. */
void TestWithoutAFanTheClockIsThrottled() {
  constexpr const char *kName = "no fan";
  StartCase(0);
  CCPUThrottle throttle(CPUSpeedMaximum);
  bool touched = false;
  for (const TGPIOPinRecord &pin : CGPIOPin::Records()) {
    touched = touched || pin.assigned;
  }
  prvsly::test::Check(!touched, kName, "no GPIO pin is assigned");
  prvsly::test::Check(g_Firmware.clock == kMaxClockHz, kName, "the CPU clock starts at its maximum");
  prvsly::test::Check(UpdateAt(throttle, kHot) && g_Firmware.clock == kMinClockHz, kName,
                      "the CPU clock drops to its minimum above 60 C");
}

/**
 * @brief A pin the application names outside 2 to 53, the range of
 *        `gpiofanpin=`, is ignored and logged once, no pin is touched, and the
 *        CPU clock is throttled as without a fan.
 * @param nPin The pin, `kPinBelowRange` or `kPinAboveRange`.
 * @param name The case's name, for the checks.
 */
void TestAPinOutOfRangeIsIgnored(unsigned nPin, const char *name) {
  StartCase(0);
  const unsigned written = CLogger::Get()->Written();
  CCPUThrottle throttle(CPUSpeedMaximum, nPin);
  bool touched = false;
  for (const TGPIOPinRecord &pin : CGPIOPin::Records()) {
    touched = touched || pin.assigned;
  }
  prvsly::test::Check(!touched, name, "no GPIO pin is assigned");
  const std::string expected = "Fan pin " + std::to_string(nPin) + " ignored";
  prvsly::test::Check(CLogger::Get()->Written() == written + 1 && CLogger::Get()->Last() == expected, name,
                      "the pin is logged once");
  prvsly::test::Check(UpdateAt(throttle, kHot) && g_Firmware.clock == kMinClockHz, name,
                      "the CPU clock drops to its minimum above 60 C");
}

}  // namespace

CBcmMailBox::CBcmMailBox(unsigned nChannel, boolean bEarlyUse) : m_nChannel(nChannel), m_bEarlyUse(bEarlyUse) {}

CBcmMailBox::~CBcmMailBox() = default;

CBcmPropertyTags::CBcmPropertyTags(boolean bEarlyUse) : m_MailBox(0, bEarlyUse) {}

CBcmPropertyTags::~CBcmPropertyTags() = default;

/**
 * @brief The stand-in firmware: answers the tags the throttle asks for from
 *        `g_Firmware`, and records a new ARM clock.
 * @param nTagId The tag.
 * @param pTag The tag's structure, of the type Circle's
 *        `lib/cputhrottle.cpp` passes for that tag.
 * @param nTagSize The size of that structure; unused.
 * @param nRequestParmSize The bytes of request parameters; unused.
 * @return `TRUE` for the tags below, `FALSE` for any other.
 */
boolean CBcmPropertyTags::GetTag(u32 nTagId, void *pTag, [[maybe_unused]] unsigned nTagSize,
                                 [[maybe_unused]] unsigned nRequestParmSize) {
  switch (nTagId) {
  case PROPTAG_GET_MIN_CLOCK_RATE:
    static_cast<TPropertyTagClockRate *>(pTag)->nRate = kMinClockHz;
    return TRUE;
  case PROPTAG_GET_MAX_CLOCK_RATE:
    static_cast<TPropertyTagClockRate *>(pTag)->nRate = kMaxClockHz;
    return TRUE;
  case PROPTAG_GET_CLOCK_RATE:
    static_cast<TPropertyTagClockRate *>(pTag)->nRate = g_Firmware.clock;
    return TRUE;
  case PROPTAG_SET_CLOCK_RATE:
    g_Firmware.clock = static_cast<TPropertyTagSetClockRate *>(pTag)->nRate;
    g_Firmware.clock_sets++;
    return TRUE;
  case PROPTAG_GET_MAX_TEMPERATURE:
    static_cast<TPropertyTagTemperature *>(pTag)->nValue = kMaxTemperature;
    return TRUE;
  case PROPTAG_GET_TEMPERATURE:
    static_cast<TPropertyTagTemperature *>(pTag)->nValue = g_Firmware.temperature;
    return TRUE;
  default:
    return FALSE;
  }
}

/**
 * @brief Runs the cases one after the other; each constructs and destroys
 *        the one throttle the system may have.
 * @return `0` if every check held, `1` otherwise.
 */
int main() {
  TestTheApplicationNamesTheFanPin();
  TestTheCmdlineOptionWins();
  TestWithoutAFanTheClockIsThrottled();
  TestAPinOutOfRangeIsIgnored(kPinBelowRange, "fan pin 1");
  TestAPinOutOfRangeIsIgnored(kPinAboveRange, "fan pin 54");
  return prvsly::test::Finish();
}
