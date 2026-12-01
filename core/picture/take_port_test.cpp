/**
 * @file take_port_test.cpp
 * @brief Tests the order in which a screen takes an HDMI port
 *        (`take_port.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/take_port.hpp"

#include "core/testing/check.hpp"

#include <array>
#include <cstddef>

namespace {

using prvsly::TakePort;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "take port";

/** @brief A step of taking a port, as the test records it. */
enum class Step {
  None,     ///< No step; what an unused slot of `Steps` holds.
  Attach,   ///< The port was taken.
  SetMode,  ///< The port's mode was set.
  Place,    ///< The picture was placed.
};

/// The most steps one `TakePort()` takes: `3`.
constexpr std::size_t kMostSteps = 3;

/** @brief The steps one `TakePort()` took, in their order. */
struct Steps {
  std::array<Step, kMostSteps> taken{};  ///< The steps; `Step::None` where none was taken.
  std::size_t count = 0;                 ///< How many were taken; `0` at first.

  /**
   * @brief Records a step.
   * @param step The step taken.
   */
  void Took(Step step) { taken.at(count++) = step; }
};

/**
 * @brief Takes a port with steps that record themselves.
 * @param steps Where the steps are recorded.
 * @param attached What taking the port gives.
 * @param placed What placing the picture gives.
 * @return What `TakePort()` gives.
 */
bool Take(Steps &steps, bool attached, bool placed) {
  return TakePort(
      [&] {
        steps.Took(Step::Attach);
        return attached;
      },
      [&] { steps.Took(Step::SetMode); },
      [&] {
        steps.Took(Step::Place);
        return placed;
      });
}

/**
 * @brief The firmware's mode is set over before the picture is placed: the
 *        start with the display on either port, the start without one and
 *        a plug, a display plugged in again, and the cube's own display.
 */
void TestModeBeforePicture() {
  Steps steps;
  const bool taken = Take(steps, true, true);
  Check(taken && steps.count == kMostSteps && steps.taken.at(0) == Step::Attach &&
            steps.taken.at(1) == Step::SetMode && steps.taken.at(2) == Step::Place,
        kName, "the port, then its own mode, then the picture in it");
}

/** @brief A port that can't be taken gets no mode and no picture. */
void TestPortNotTaken() {
  Steps steps;
  const bool taken = Take(steps, false, true);
  Check(!taken && steps.count == 1 && steps.taken.at(0) == Step::Attach, kName,
        "a port that can't be taken: nothing more");
}

/** @brief A picture that can't be placed fails the take, after its mode. */
void TestPictureNotPlaced() {
  Steps steps;
  const bool taken = Take(steps, true, false);
  Check(!taken && steps.count == kMostSteps && steps.taken.at(1) == Step::SetMode, kName,
        "a picture that can't be placed: the port's mode was set first all the same");
}

}  // namespace

int main() {
  TestModeBeforePicture();
  TestPortNotTaken();
  TestPictureNotPlaced();
  return prvsly::test::Finish();
}
