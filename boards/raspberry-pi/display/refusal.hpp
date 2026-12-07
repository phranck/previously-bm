/**
 * @file refusal.hpp
 * @brief Why an HVS takes over no channel, as the log names it.
 *
 * Both boards' `Hvs::Attach()` note the check that refused a port or the HVS
 * as a whole (`HvsChannel::RefusePort()`, `HvsChannel::Refuse()`), and
 * `DisplayCore::Attach()` names each in the warning it logs before the
 * picture falls back to the firmware's framebuffer. Knows nothing of the
 * hardware, so the host tests (`display_test.cpp`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_REFUSAL_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_REFUSAL_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace kms {

/// The HDMI ports both boards have: `2`, HDMI0 and HDMI1. Each board's
/// `hvs_output.cpp` checks its `Ports` table against it.
constexpr std::size_t kHdmiPorts = 2;

/** @brief The check that kept an HVS from taking over a channel. */
enum class Refusal : std::uint8_t {
  kNone,              ///< Nothing refused: the port was not tried, or was taken. The default.
  kHvsStopped,        ///< The HVS doesn't run: its control's enable bit is clear.
  kUnknownStepping,   ///< The Pi 5's HVS is neither stepping C nor D.
  kPixelValveStopped, ///< The port's pixel valve doesn't run (`PixelValveRunning()`).
  kNoChannel,         ///< The Pi 4's output mux names no channel for the port (`hvs::MuxNone`).
  kChannelElsewhere,  ///< The Pi 5's channel 1 feeds another output than the port's.
  kChannelStopped,    ///< The port's channel is not enabled, or its state reads stopped.
  kNoSize,            ///< The Pi 4's channel has a width or a height of `0`.
  kListOutside,       ///< The Pi 4's firmware list starts past display list memory.
  kNoListRoom,        ///< No region of display list memory is clear of the lists in use.
  kNoPrefetchHandle,  ///< The Pi 5 has no prefetch handle left for the kernel's plane.
};

/**
 * @brief The words the log names a refusal with.
 * @param refusal The refusal.
 * @return A phrase that completes "HDMI0: …" or stands alone, such as
 *         `"its HVS channel is stopped"`; `"nothing"` for `Refusal::kNone`,
 *         which the log leaves out.
 */
constexpr std::string_view RefusalText(Refusal refusal) {
  switch (refusal) {
  case Refusal::kNone:
    return "nothing";
  case Refusal::kHvsStopped:
    return "the HVS is stopped";
  case Refusal::kUnknownStepping:
    return "the HVS is of an unknown stepping";
  case Refusal::kPixelValveStopped:
    return "its pixel valve is stopped";
  case Refusal::kNoChannel:
    return "no HVS channel feeds it";
  case Refusal::kChannelElsewhere:
    return "its HVS channel feeds another output";
  case Refusal::kChannelStopped:
    return "its HVS channel is stopped";
  case Refusal::kNoSize:
    return "its HVS channel has no size";
  case Refusal::kListOutside:
    return "the firmware's display list lies outside display list memory";
  case Refusal::kNoListRoom:
    return "no display list memory is free";
  case Refusal::kNoPrefetchHandle:
    return "no prefetch handle is free";
  }
  return "nothing";
}

/** @brief What refused as an HVS last tried to take a channel over. */
struct Refusals {
  /// What refused for the HVS as a whole, before any port was tried or once
  /// one was found; `Refusal::kNone` by default.
  Refusal hvs = Refusal::kNone;
  /// What refused each port, HDMI0's first; `Refusal::kNone` by default and
  /// for a port that was not tried or was taken.
  std::array<Refusal, kHdmiPorts> ports{};
};

/**
 * @brief Writes what refused, for the warning `DisplayCore::Attach()` logs.
 * @tparam Line A log line or text line that takes `std::string_view` and
 *         `unsigned` with `<<`.
 * @param line The line, written to from its end.
 * @param refusals What refused.
 * @return @p line, with `" ("`, each port's refusal as `"HDMI0: its HVS
 *         channel is stopped"`, then the HVS's, joined by `", "`, and `")"`;
 *         unchanged where nothing refused.
 */
template <typename Line>
Line &WriteRefusals(Line &line, const Refusals &refusals) {
  bool written = false;
  const auto next = [&]() -> Line & {
    line << std::string_view(written ? ", " : " (");
    written = true;
    return line;
  };
  for (unsigned port = 0; port < kHdmiPorts; port++) {
    if (refusals.ports.at(port) != Refusal::kNone) {
      next() << "HDMI" << port << ": " << RefusalText(refusals.ports.at(port));
    }
  }
  if (refusals.hvs != Refusal::kNone) {
    next() << RefusalText(refusals.hvs);
  }
  if (written) {
    line << std::string_view(")");
  }
  return line;
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_REFUSAL_HPP_
