/**
 * @file sound_state.cpp
 * @brief Which of the Pi's sound outputs plays, and its name: see
 *        `sound_state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/sound/sound_state.hpp"

namespace prvsly {

namespace {

/**
 * @brief The state of an output, without its name yet.
 * @param port The output.
 * @return @p port, with an empty name.
 */
SoundState Plays(SoundPort port) {
  SoundState state;
  state.port = port;
  return state;
}

}  // namespace

SoundState UsbSoundState(std::string_view product) {
  SoundState state = Plays(SoundPort::Usb);
  state.name << (product.empty() ? kUnnamedUsbSound : product);
  return state;
}

SoundState HdmiSoundState(unsigned hdmi) {
  SoundState state = Plays(SoundPort::Hdmi);
  state.name << kHdmiSoundName << hdmi;
  return state;
}

SoundState HeadphoneJackSoundState() {
  SoundState state = Plays(SoundPort::HeadphoneJack);
  state.name << kHeadphoneJackSoundName;
  return state;
}

}  // namespace prvsly
