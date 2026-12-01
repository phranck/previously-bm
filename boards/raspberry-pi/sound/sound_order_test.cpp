//
// sound_order_test.cpp
//
// Tests which of the Pi's sound outputs the audio_out setting tries, and in
// which order (boards/raspberry-pi/sound/sound_order.hpp): the board's
// choice, with a USB sound device and without; a USB sound device asked for,
// with one plugged in and without; HDMI alone; the headphone jack on a board
// with one and on one without; and how the sound follows a USB sound device
// plugged in later, removed, and plugged into another socket; where the sound
// goes once HDMI's display is gone, and once a display comes; and the state of the output playing
// (core/sound/sound_state.hpp) that each of these leaves.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/sound/sound_order.hpp"
#include "core/sound/sound_state.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <initializer_list>
#include <string_view>

namespace {

using prvsly::SoundBoard;
using prvsly::SoundChoice;
using prvsly::SoundOutputOrder;
using prvsly::SoundPort;
using prvsly::SoundState;
using prvsly::SoundSwitch;
using prvsly::SoundSwitchOrder;
using prvsly::test::Check;

constexpr const char *kName = "pi sound order";

/// A Pi 4 B with a display: a headphone jack, no USB sound device.
constexpr SoundBoard kPi4{.usb = false, .jack = true, .display = true};
/// A Pi 400 or 5 with a display: no headphone jack, no USB sound device.
constexpr SoundBoard kNoJack{.usb = false, .jack = false, .display = true};
/// A Pi 4 B with a display and a USB sound device.
constexpr SoundBoard kPi4Usb{.usb = true, .jack = true, .display = true};
/// A Pi 400 or 5 with a display and a USB sound device.
constexpr SoundBoard kNoJackUsb{.usb = true, .jack = false, .display = true};
/// A Pi 4 B without a display.
constexpr SoundBoard kPi4Headless{.usb = false, .jack = true, .display = false};
/// A Pi 400 or 5 without a display.
constexpr SoundBoard kNoJackHeadless{.usb = false, .jack = false, .display = false};

/**
 * @brief Whether an order tries exactly these outputs, in this order.
 * @param order The order.
 * @param ports The outputs expected.
 * @return `true` if they match.
 */
bool Tries(const prvsly::SoundOrder &order, std::initializer_list<SoundPort> ports) {
  return std::ranges::equal(order.Tried(), ports);
}

/// The product string of the USB sound box plugged in first: `"USB Audio Device"`.
constexpr std::string_view kBox = "USB Audio Device";
/// The product string of a second box, plugged into another socket: `"Sound Blaster Play! 3"`.
constexpr std::string_view kOtherBox = "Sound Blaster Play! 3";
/// The HDMI port the tests' display is on: `0`, HDMI0.
constexpr unsigned kDisplayHdmi = 0;

/**
 * @brief The state of an output that starts.
 * @param port The output.
 * @param product The product string of a USB sound device, for `SoundPort::Usb`.
 * @return Its state, with HDMI on `kDisplayHdmi`.
 */
SoundState Started(SoundPort port, std::string_view product) {
  switch (port) {
  case SoundPort::Usb:
    return prvsly::UsbSoundState(product);
  case SoundPort::Hdmi:
    return prvsly::HdmiSoundState(kDisplayHdmi);
  case SoundPort::HeadphoneJack:
    return prvsly::HeadphoneJackSoundState();
  }
  return {};
}

/**
 * @brief The state a switch leaves where every output it tries starts, as
 *        `Pi4Sound::Attach()` plays the first of them that does.
 * @param before The state before the switch.
 * @param change What `SoundSwitchOrder()` says.
 * @param product The product string of a USB sound device the switch tries.
 * @return The first output tried, else nothing where the switch drops the
 *         output playing, else @p before.
 */
SoundState After(const SoundState &before, const SoundSwitch &change, std::string_view product) {
  if (!change.order.Tried().empty()) {
    return Started(change.order.Tried().front(), product);
  }
  return change.drop ? SoundState{} : before;
}

/**
 * @brief Whether a state is an output with a name.
 * @param state The state.
 * @param port The output expected.
 * @param name The name expected.
 * @return `true` if both match.
 */
bool Is(const SoundState &state, SoundPort port, std::string_view name) { return state.port == port && state.name.View() == name; }

void TestAuto() {
  Check(Tries(SoundOutputOrder(SoundChoice::Auto, kPi4), {SoundPort::Hdmi, SoundPort::HeadphoneJack}), kName,
        "auto tries HDMI, then the headphone jack");
  Check(Tries(SoundOutputOrder(SoundChoice::Auto, kNoJack), {SoundPort::Hdmi}), kName,
        "auto tries HDMI alone without a headphone jack");
  Check(!SoundOutputOrder(SoundChoice::Auto, kNoJack).jack_missing, kName, "auto warns of no missing jack");
  Check(Tries(SoundOutputOrder(SoundChoice::Auto, kPi4Usb), {SoundPort::Usb, SoundPort::Hdmi, SoundPort::HeadphoneJack}),
        kName, "auto tries a USB sound device first, then HDMI, then the headphone jack");
  Check(Tries(SoundOutputOrder(SoundChoice::Auto, kNoJackUsb), {SoundPort::Usb, SoundPort::Hdmi}), kName,
        "auto tries a USB sound device, then HDMI, without a headphone jack");
  Check(!SoundOutputOrder(SoundChoice::Auto, kPi4).usb_missing, kName, "auto warns of no missing USB sound device");
  Check(Tries(SoundOutputOrder(SoundChoice::Auto, kPi4Headless), {SoundPort::HeadphoneJack}), kName,
        "auto skips HDMI without a display, where forced hotplug runs a port anyway");
  Check(Tries(SoundOutputOrder(SoundChoice::Auto, kNoJackHeadless), {}), kName,
        "auto tries nothing without a display or a jack, until a display comes");
  Check(Tries(SoundOutputOrder(SoundChoice::Hdmi, kPi4Headless), {SoundPort::Hdmi}), kName,
        "hdmi tries HDMI without a display too, as asked");
  Check(Tries(prvsly::DisplayGoneOrder(SoundChoice::Auto, kPi4Headless), {SoundPort::HeadphoneJack}), kName,
        "auto moves on to the headphone jack as HDMI's display goes, whatever the board says of it");
  const prvsly::SoundSwitch removed = SoundSwitchOrder(SoundChoice::Auto, kPi4Headless, true);
  Check(removed.drop && Tries(removed.order, {SoundPort::HeadphoneJack}), kName,
        "auto goes to the headphone jack without a display once the USB sound device is removed");
}

void TestUsb() {
  const prvsly::SoundOrder with_usb = SoundOutputOrder(SoundChoice::Usb, kPi4Usb);
  Check(Tries(with_usb, {SoundPort::Usb}) && !with_usb.usb_missing, kName, "usb tries the USB sound device alone");
  const prvsly::SoundOrder without = SoundOutputOrder(SoundChoice::Usb, kPi4);
  Check(Tries(without, {}) && without.usb_missing, kName,
        "usb without a USB sound device tries nothing, and the log hears of it");
  const prvsly::SoundOrder pi5 = SoundOutputOrder(SoundChoice::Usb, kNoJack);
  Check(Tries(pi5, {}) && pi5.usb_missing && !pi5.jack_missing, kName,
        "usb without a USB sound device or a jack tries nothing, HDMI neither");
}

void TestHdmi() {
  Check(Tries(SoundOutputOrder(SoundChoice::Hdmi, kPi4), {SoundPort::Hdmi}), kName, "hdmi tries HDMI alone");
  Check(Tries(SoundOutputOrder(SoundChoice::Hdmi, kPi4Usb), {SoundPort::Hdmi}), kName,
        "hdmi tries HDMI alone with a USB sound device too");
}

void TestHeadphones() {
  const prvsly::SoundOrder with_jack = SoundOutputOrder(SoundChoice::Headphones, kPi4);
  Check(Tries(with_jack, {SoundPort::HeadphoneJack}) && !with_jack.jack_missing, kName,
        "headphones try the headphone jack alone");
  const prvsly::SoundOrder without = SoundOutputOrder(SoundChoice::Headphones, kNoJack);
  Check(Tries(without, {SoundPort::Hdmi}) && without.jack_missing, kName,
        "headphones without a jack try HDMI, and warn of it");
  Check(Tries(SoundOutputOrder(SoundChoice::Headphones, kPi4Usb), {SoundPort::HeadphoneJack}), kName,
        "headphones try the headphone jack alone with a USB sound device too");
}

void TestFollows() {
  Check(prvsly::FollowsUsb(SoundChoice::Auto) && prvsly::FollowsUsb(SoundChoice::Usb), kName,
        "auto and usb follow the USB sound devices");
  Check(!prvsly::FollowsUsb(SoundChoice::Hdmi) && !prvsly::FollowsUsb(SoundChoice::Headphones), kName,
        "hdmi and headphones stay on their output");
}

void TestAppear() {
  const prvsly::SoundSwitch over_hdmi = SoundSwitchOrder(SoundChoice::Auto, kPi4Usb, false);
  Check(!over_hdmi.drop && Tries(over_hdmi.order, {SoundPort::Usb}), kName,
        "auto tries a USB sound device plugged in later, and HDMI plays on if it doesn't start");
  const prvsly::SoundSwitch silent = SoundSwitchOrder(SoundChoice::Usb, kNoJackUsb, false);
  Check(!silent.drop && Tries(silent.order, {SoundPort::Usb}) && !silent.order.usb_missing, kName,
        "usb tries a USB sound device plugged in later");
  Check(Tries(SoundSwitchOrder(SoundChoice::Hdmi, kPi4Usb, false).order, {}) &&
            Tries(SoundSwitchOrder(SoundChoice::Headphones, kPi4Usb, false).order, {}),
        kName, "hdmi and headphones try no USB sound device plugged in later");
  const prvsly::SoundSwitch nothing = SoundSwitchOrder(SoundChoice::Auto, kPi4, false);
  Check(!nothing.drop && Tries(nothing.order, {}), kName, "without a change, auto changes nothing");
}

void TestRemove() {
  const prvsly::SoundSwitch pi4 = SoundSwitchOrder(SoundChoice::Auto, kPi4, true);
  Check(pi4.drop && Tries(pi4.order, {SoundPort::Hdmi, SoundPort::HeadphoneJack}), kName,
        "auto goes back to HDMI, then the headphone jack, once the USB sound device is removed");
  const prvsly::SoundSwitch pi5 = SoundSwitchOrder(SoundChoice::Auto, kNoJack, true);
  Check(pi5.drop && Tries(pi5.order, {SoundPort::Hdmi}), kName,
        "auto goes back to HDMI on a board without a headphone jack");
  const prvsly::SoundSwitch usb = SoundSwitchOrder(SoundChoice::Usb, kPi4, true);
  Check(usb.drop && Tries(usb.order, {}) && usb.order.usb_missing, kName,
        "usb plays nothing once the USB sound device is removed, and the log says so");
  Check(!SoundSwitchOrder(SoundChoice::Hdmi, kPi4, true).drop && !SoundSwitchOrder(SoundChoice::Headphones, kPi4, true).drop,
        kName, "hdmi and headphones drop nothing as a USB sound device is removed");
}

void TestOtherSocket() {
  const prvsly::SoundSwitch auto_moved = SoundSwitchOrder(SoundChoice::Auto, kPi4Usb, true);
  Check(auto_moved.drop && Tries(auto_moved.order, {SoundPort::Usb, SoundPort::Hdmi, SoundPort::HeadphoneJack}), kName,
        "auto tries a USB sound device plugged into another socket first as the first is removed");
  const prvsly::SoundSwitch usb_moved = SoundSwitchOrder(SoundChoice::Usb, kNoJackUsb, true);
  Check(usb_moved.drop && Tries(usb_moved.order, {SoundPort::Usb}) && !usb_moved.order.usb_missing, kName,
        "usb tries a USB sound device plugged into another socket as the first is removed");
}

void TestDisplayGone() {
  Check(Tries(prvsly::DisplayGoneOrder(SoundChoice::Auto, kPi4), {SoundPort::HeadphoneJack}), kName,
        "auto moves on to the headphone jack once HDMI's display is gone");
  Check(Tries(prvsly::DisplayGoneOrder(SoundChoice::Auto, kNoJack), {}), kName,
        "auto tries nothing else without a headphone jack, so HDMI plays on");
  Check(Tries(prvsly::DisplayGoneOrder(SoundChoice::Hdmi, kPi4), {}), kName, "hdmi stays on HDMI as its display goes");
  Check(Tries(prvsly::DisplayGoneOrder(SoundChoice::Headphones, kNoJack), {}), kName,
        "headphones on a board without a jack stay on HDMI as its display goes");
  Check(Tries(prvsly::DisplayGoneOrder(SoundChoice::Usb, kPi4), {}), kName, "usb never plays HDMI, so it tries nothing");
}

void TestDisplayCame() {
  using prvsly::DisplayCameOrder;
  using prvsly::SoundPlaying;
  const SoundPlaying jack{.port = SoundPort::HeadphoneJack};
  const SoundPlaying usb{.port = SoundPort::Usb};
  const SoundPlaying hdmi_there{.port = SoundPort::Hdmi, .on_display = true};
  const SoundPlaying hdmi_elsewhere{.port = SoundPort::Hdmi};
  Check(Tries(DisplayCameOrder(SoundChoice::Auto, kPi4, jack), {SoundPort::Hdmi}), kName,
        "auto moves from the headphone jack to HDMI as a display comes");
  Check(Tries(DisplayCameOrder(SoundChoice::Auto, kNoJack, SoundPlaying{}), {SoundPort::Hdmi}), kName,
        "auto starts HDMI as a display comes where nothing plays");
  Check(Tries(DisplayCameOrder(SoundChoice::Auto, kPi4, usb), {}), kName,
        "auto stays on the USB sound device as a display comes");
  Check(Tries(DisplayCameOrder(SoundChoice::Auto, kPi4, hdmi_elsewhere), {SoundPort::Hdmi}), kName,
        "auto moves HDMI to the port the display came into");
  Check(Tries(DisplayCameOrder(SoundChoice::Auto, kPi4, hdmi_there), {}), kName,
        "auto leaves HDMI playing on the port the display came into");
  Check(Tries(DisplayCameOrder(SoundChoice::Hdmi, kPi4, hdmi_elsewhere), {SoundPort::Hdmi}), kName,
        "hdmi moves to the port the display came into");
  Check(Tries(DisplayCameOrder(SoundChoice::Hdmi, kPi4, hdmi_there), {}), kName,
        "hdmi leaves HDMI playing on the port the display came into");
  Check(Tries(DisplayCameOrder(SoundChoice::Headphones, kPi4, jack), {}), kName,
        "headphones stay on the headphone jack as a display comes");
  const prvsly::SoundOrder no_jack = DisplayCameOrder(SoundChoice::Headphones, kNoJack, hdmi_elsewhere);
  Check(Tries(no_jack, {SoundPort::Hdmi}) && !no_jack.jack_missing, kName,
        "headphones on a board without a jack follow the display on HDMI, without a second warning");
  Check(Tries(DisplayCameOrder(SoundChoice::Usb, kPi4, SoundPlaying{}), {}), kName,
        "usb tries nothing as a display comes");
}

void TestTheStateFollowsTheBox() {
  const SoundState hdmi = prvsly::HdmiSoundState(kDisplayHdmi);
  const SoundState box = After(hdmi, SoundSwitchOrder(SoundChoice::Auto, kPi4Usb, false), kBox);
  Check(Is(box, SoundPort::Usb, kBox), kName, "a box plugged in takes over from HDMI, and the state names it by its product");
  Check(Is(After(SoundState{}, SoundSwitchOrder(SoundChoice::Usb, kNoJackUsb, false), kBox), SoundPort::Usb, kBox), kName,
        "usb goes from nothing to the box plugged in");
  Check(Is(After(box, SoundSwitchOrder(SoundChoice::Auto, kPi4, true), {}), SoundPort::Hdmi, "HDMI0"), kName,
        "auto goes back to HDMI0 once the box is removed");
  const SoundState silent = After(box, SoundSwitchOrder(SoundChoice::Usb, kPi4, true), {});
  Check(!silent.port && silent.name.View().empty(), kName, "usb goes to nothing once the box is removed");
  Check(Is(After(box, SoundSwitchOrder(SoundChoice::Auto, kPi4Usb, true), kOtherBox), SoundPort::Usb, kOtherBox), kName,
        "a box on another socket takes over as the first is removed, named by its own product");
  Check(Is(After(silent, SoundSwitchOrder(SoundChoice::Usb, kNoJackUsb, false), kBox), SoundPort::Usb, kBox), kName,
        "usb plays the box again once it is plugged back in");
  Check(Is(After(hdmi, SoundSwitchOrder(SoundChoice::Hdmi, kPi4Usb, false), kBox), SoundPort::Hdmi, "HDMI0"), kName,
        "hdmi stays on HDMI0 as a box is plugged in");
}

}  // namespace

int main() {
  TestAuto();
  TestUsb();
  TestHdmi();
  TestHeadphones();
  TestFollows();
  TestAppear();
  TestRemove();
  TestOtherSocket();
  TestDisplayGone();
  TestDisplayCame();
  TestTheStateFollowsTheBox();
  return prvsly::test::Finish();
}
