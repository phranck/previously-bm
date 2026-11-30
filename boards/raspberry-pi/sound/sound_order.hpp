/**
 * @file sound_order.hpp
 * @brief Which of the Pi's sound outputs the `audio_out` setting tries, in
 *        which order, and how the sound follows a USB sound device that is
 *        plugged in or removed.
 *
 * `Pi4Sound::Initialize()` (`sound_output.cpp`) tries the outputs in this
 * order as the Pi starts and keeps the first that plays, and
 * `Pi4Sound::Attach()` switches them as USB's plug and play finds a change.
 * `Pi4Sound::FollowDisplay()` moves the sound off HDMI once its display is
 * gone. Knows nothing of Circle, so `sound_order_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_ORDER_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_ORDER_HPP_

#include "core/sound/sound_port.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly {

/**
 * @brief Where the sound goes: the `audio_out` setting, as `HostAv`'s
 *        `SoundOutput()` in `boards/raspberry-pi/kernel/host_av_pi4.cpp`
 *        reads it. `Pi4Sound::Output` is this.
 */
enum class SoundChoice {
  /// A USB sound device, then HDMI where a display is plugged in, then the
  /// headphone jack where the board has one: `audio_out=auto`, the default,
  /// and anything unknown. A display that comes takes the sound to HDMI. A USB
  /// sound device plugged in later takes the sound over, and once it is
  /// removed the sound goes back to HDMI, then the headphone jack.
  Auto,
  /// HDMI alone, and no sound if the display takes none: `audio_out=hdmi`.
  /// USB sound devices change nothing.
  Hdmi,
  /// The headphone jack alone: `audio_out=analog` or `headphones`. HDMI
  /// alone on a board without one, the Pi 400 and 5, with a warning in the
  /// log. USB sound devices change nothing.
  Headphones,
  /// A USB sound device alone: `audio_out=usb`. It names one device, so
  /// without one nothing plays and the log says so, where `Headphones` on a
  /// board without a jack plays on HDMI. One plugged in later takes the
  /// sound, and once it is removed nothing plays until one is plugged in
  /// again.
  Usb,
};

/**
 * @brief Whether a setting follows the USB sound devices plugged in and
 *        removed.
 * @param choice What `audio_out` asks for.
 * @return `true` for `Auto` and `Usb`, which `SoundSwitchOrder()` switches;
 *         `false` for `Hdmi` and `Headphones`, which stay on their output.
 */
constexpr bool FollowsUsb(SoundChoice choice) { return choice == SoundChoice::Auto || choice == SoundChoice::Usb; }

/** @brief What the board has now, of the outputs that can be missing. */
struct SoundBoard {
  /// `true` where a USB sound device with an output is plugged in, at start
  /// or, for `SoundSwitchOrder()`, one that has not been tried yet; `false`,
  /// the default, without one.
  bool usb = false;
  /// `true` on a board with a headphone jack, the Pi 4 B; `false`, the
  /// default, on the Pi 400, 5, 500 and 500+.
  bool jack = false;
  /// `true` where a display is plugged into an HDMI port, as its hot plug
  /// line says; `false`, the default, without one. `hdmi_force_hotplug`
  /// runs a port without a display, where HDMI starts but nobody hears it.
  bool display = false;
};

/** @brief The outputs to try, in order, and what to warn of in the log. */
struct SoundOrder {
  /// The outputs, the first `count` of them in the order they are tried; the
  /// rest are unused. An order holds at most `kSoundPortCount`, one of each
  /// `SoundPort`. Each is `SoundPort::Usb`, the first, until set.
  std::array<SoundPort, kSoundPortCount> ports{};
  /// How many of `ports` are tried, `0` to `kSoundPortCount`; `0` by default.
  std::size_t count = 0;
  /// `true` where the headphone jack was asked for on a board without one,
  /// and HDMI plays instead; `false` by default. The log warns of it.
  bool jack_missing = false;
  /// `true` where a USB sound device was asked for and none is plugged in,
  /// so nothing is tried; `false` by default. The log says so.
  bool usb_missing = false;

  /**
   * @brief The outputs to try.
   * @return The first `count` of `ports`, in order.
   */
  [[nodiscard]] constexpr std::span<const SoundPort> Tried() const { return std::span{ports}.first(count); }
};

/**
 * @brief The outputs a setting tries, in order, on a board.
 * @param choice What `audio_out` asks for; see `SoundChoice` for each.
 * @param board The outputs the board has.
 * @return `Auto`: a USB sound device if the board has one, then
 *         HDMI if a display is plugged in, then the headphone jack if the
 *         board has one; nothing on a board with none of them, until a
 *         display comes (`DisplayCameOrder()`). `Usb`: the USB
 *         sound device; nothing, with `usb_missing` set, without one. `Hdmi`:
 *         HDMI. `Headphones`: the headphone jack; HDMI on a board without
 *         one, with `jack_missing` set.
 */
constexpr SoundOrder SoundOutputOrder(SoundChoice choice, SoundBoard board) {
  SoundOrder order{};
  const auto add = [&order](SoundPort port) {
    order.ports.at(order.count) = port;
    ++order.count;
  };
  switch (choice) {
  case SoundChoice::Hdmi:
    add(SoundPort::Hdmi);
    return order;
  case SoundChoice::Headphones:
    order.jack_missing = !board.jack;
    add(board.jack ? SoundPort::HeadphoneJack : SoundPort::Hdmi);
    return order;
  case SoundChoice::Usb:
    order.usb_missing = !board.usb;
    if (board.usb) {
      add(SoundPort::Usb);
    }
    return order;
  case SoundChoice::Auto:
    break;
  }
  if (board.usb) {
    add(SoundPort::Usb);
  }
  if (board.display) {
    add(SoundPort::Hdmi);
  }
  if (board.jack) {
    add(SoundPort::HeadphoneJack);
  }
  return order;
}

/** @brief What a change in the USB sound devices does to the sound. */
struct SoundSwitch {
  /// `true` where the output playing is gone and is given up first, so
  /// nothing plays unless one of `order` starts; `false`, the default, where
  /// it plays on unless one of `order` starts and takes its place.
  bool drop = false;
  /// The outputs to try, in order; the first that starts plays from then on.
  /// Empty, the default, where nothing is tried.
  SoundOrder order{};
};

/**
 * @brief How the sound follows a USB sound device plugged in or removed.
 * @param choice What `audio_out` asks for; see `SoundChoice` for each.
 * @param board The outputs the board has now: `usb` where a USB sound device
 *        is plugged in that has not been tried yet.
 * @param usb_gone `true` where the USB sound device playing was removed;
 *        `false` where it plays on, or where none plays.
 * @return For `Hdmi` and `Headphones`, nothing. For `Auto` and `Usb`, after
 *         a removal the output playing is dropped and `SoundOutputOrder()`
 *         is tried for the board now: a USB sound device plugged in on
 *         another socket first, then for `Auto` HDMI and the headphone jack,
 *         and for `Usb` nothing, with `usb_missing` set, without one. Without
 *         a removal, a USB sound device not tried yet is tried, and the
 *         output playing plays on if it doesn't start.
 */
constexpr SoundSwitch SoundSwitchOrder(SoundChoice choice, SoundBoard board, bool usb_gone) {
  SoundSwitch change{};
  if (!FollowsUsb(choice)) {
    return change;
  }
  if (usb_gone) {
    change.drop = true;
    change.order = SoundOutputOrder(choice, board);
    return change;
  }
  if (board.usb) {
    change.order = SoundOutputOrder(SoundChoice::Usb, board);
  }
  return change;
}

/**
 * @brief Where the sound playing on HDMI moves once HDMI's display is gone.
 * @param choice What `audio_out` asks for; see `SoundChoice` for each.
 * @param board The outputs the board has.
 * @return For `Auto`, the outputs `SoundOutputOrder()` tries after HDMI: the
 *         headphone jack where the board has one. Nothing for the rest:
 *         `Hdmi` asks for HDMI alone, `Headphones` plays HDMI only on a board
 *         without a jack, and `Usb` never plays HDMI. HDMI plays on where
 *         nothing is tried or nothing tried starts.
 */
constexpr SoundOrder DisplayGoneOrder(SoundChoice choice, SoundBoard board) {
  SoundOrder order{};
  if (choice != SoundChoice::Auto) {
    return order;
  }
  // HDMI played, so it stands in the order whatever its hot plug line says
  // now, and the outputs after it are the ones to try.
  SoundBoard played = board;
  played.display = true;
  const SoundOrder all = SoundOutputOrder(choice, played);
  const auto after_hdmi = std::ranges::find(all.Tried(), SoundPort::Hdmi) + 1;
  for (const SoundPort port : std::span{after_hdmi, all.Tried().end()}) {
    order.ports.at(order.count) = port;
    ++order.count;
  }
  return order;
}

/** @brief What plays as a display comes. */
struct SoundPlaying {
  /// The output playing; `std::nullopt`, the default, where nothing plays.
  std::optional<SoundPort> port;
  /// `true` where HDMI plays on the port the display came into; `false`, the
  /// default, where it plays on the other port or another output plays.
  bool on_display = false;
};

/**
 * @brief Where the sound moves as a display comes into an HDMI port.
 * @param choice What `audio_out` asks for; see `SoundChoice` for each.
 * @param board The outputs the board has.
 * @param playing What plays now.
 * @return HDMI, on the port the display came into, for `Auto` unless a USB
 *         sound device plays, for `Hdmi`, and for `Headphones` on a board
 *         without a jack; nothing where HDMI plays on that port already, and
 *         nothing for the rest. The output playing plays on where nothing is
 *         tried or HDMI doesn't start.
 */
constexpr SoundOrder DisplayCameOrder(SoundChoice choice, SoundBoard board, SoundPlaying playing) {
  SoundOrder order{};
  if (playing.port == SoundPort::Hdmi && playing.on_display) {
    return order;
  }
  const bool follows = (choice == SoundChoice::Auto && playing.port != SoundPort::Usb) ||
                       choice == SoundChoice::Hdmi || (choice == SoundChoice::Headphones && !board.jack);
  if (follows) {
    order.ports.at(order.count) = SoundPort::Hdmi;
    ++order.count;
  }
  return order;
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_ORDER_HPP_
