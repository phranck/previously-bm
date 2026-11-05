/**
 * @file sound_state_test.cpp
 * @brief Tests which of the Pi's sound outputs plays, and its name
 *        (`sound_state.hpp`): a USB sound device with its product name and
 *        without one, HDMI0, HDMI1, the headphone jack, and nothing.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/sound/sound_state.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::SoundPort;
using prvsly::SoundState;
using prvsly::test::Check;

constexpr const char *kName = "sound state";

/// The product string of the USB sound box the tests plug in: `"USB Audio Device"`.
constexpr std::string_view kBox = "USB Audio Device";

/// HDMI0's port number: `0`.
constexpr unsigned kHdmi0 = 0;
/// HDMI1's port number: `1`.
constexpr unsigned kHdmi1 = 1;

/// The longest name a state keeps: `prvsly::TextLine::kLengthMax`.
constexpr std::size_t kLongestName = prvsly::TextLine::kLengthMax;

/**
 * @brief Whether a state is an output with a name.
 * @param state The state.
 * @param port The output expected.
 * @param name The name expected.
 * @return `true` if both match.
 */
bool Is(const SoundState &state, SoundPort port, std::string_view name) { return state.port == port && state.name.View() == name; }

void TestAUsbSoundDeviceIsNamedByItsProduct() {
  Check(Is(prvsly::UsbSoundState(kBox), SoundPort::Usb, kBox), kName, "a USB sound device plays as usb, named by its product string");
  Check(Is(prvsly::UsbSoundState({}), SoundPort::Usb, prvsly::kUnnamedUsbSound), kName, "a USB sound device without a product string is named USB");
  const std::string longer(kLongestName + 1, 'x');
  Check(prvsly::UsbSoundState(longer).name.View().size() == kLongestName, kName, "a product string longer than a name holds keeps its first characters");
}

void TestHdmiIsNamedByItsPort() {
  Check(Is(prvsly::HdmiSoundState(kHdmi0), SoundPort::Hdmi, "HDMI0"), kName, "HDMI0 plays as hdmi, named HDMI0");
  Check(Is(prvsly::HdmiSoundState(kHdmi1), SoundPort::Hdmi, "HDMI1"), kName, "HDMI1 plays as hdmi, named HDMI1");
}

void TestTheHeadphoneJack() {
  Check(Is(prvsly::HeadphoneJackSoundState(), SoundPort::HeadphoneJack, "Headphone jack"), kName, "the headphone jack plays as jack, named Headphone jack");
}

void TestNothingPlays() {
  const SoundState none;
  Check(!none.port && none.name.View().empty(), kName, "while nothing plays, the state has no output and no name");
}

}  // namespace

int main() {
  TestAUsbSoundDeviceIsNamedByItsProduct();
  TestHdmiIsNamedByItsPort();
  TestTheHeadphoneJack();
  TestNothingPlays();
  return prvsly::test::Finish();
}
