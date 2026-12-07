/**
 * @file hvs_output.hpp
 * @brief The Pi 4 direct display driver's use of the BCM2711's HVS.
 *
 * Finds the channel that feeds the HDMI port with the display, and shows
 * planes on it through display lists of its own (`hvs_channel.hpp`), scaled
 * by the HVS with filter kernels of its own, in display list memory clear
 * of the lists on every enabled channel. The plane's line buffer goes in
 * the kernel's part of line buffer memory (`PlaneLbmBase()`).
 *
 * With a picture on each HDMI output there are two, one for each channel,
 * paired (`PairedHvs::Pair()`): each keeps its list region and line buffer
 * clear of the other's, so the planes never overlap. Host tests in
 * `display_test.cpp` (`ListRegion::FindBase()`) and
 * `pi4/pi4_display_test.cpp` (`PlaneLbmBase()`) cover the split.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_HVS_OUTPUT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_HVS_OUTPUT_HPP_

#include "boards/raspberry-pi/display/pi4/list_entry.hpp"
#include "boards/raspberry-pi/display/pi4/regs.hpp"
#include "boards/raspberry-pi/display/paired_hvs.hpp"
#include "core/hdmi/video_modes.hpp"

#include <cstdint>
#include <optional>

namespace kms {

/** @brief The BCM2711's HVS, and the channel the picture is shown on. */
class Hvs final : public PairedHvs<Hvs> {
public:
  /** @brief The HVS at bus `0x7E400000`, nothing taken over yet. */
  Hvs() : PairedHvs(FromBus(hvs::Bus)) {}
  Hvs(const Hvs &) = delete;
  Hvs &operator=(const Hvs &) = delete;
  Hvs(Hvs &&) = delete;
  Hvs &operator=(Hvs &&) = delete;
  ~Hvs() = default;

  /**
   * @brief Takes over the running channel feeding a port: the one asked for,
   *        or else a port with a display plugged in, else HDMI0, else HDMI1
   *        (`TakePort()`).
   *
   * With `hdmi_force_hotplug` in `config.txt` the firmware feeds both ports,
   * so the port with the display has to come first.
   *
   * The kernel's region goes at the first of `ListRegion::kBases` clear of
   * the lists on every enabled channel and of the paired output's region
   * (`PairedHvs::Pair()`). The firmware's list on the channel taken over is
   * kept for `Restore()`, and the channel's background is filled black.
   *
   * @param only The port to take, `0` for HDMI0 or `1` for HDMI1, as a
   *        display plugged into it asks for (`Pi4Video::TakeDisplays()`);
   *        `std::nullopt`, the default, for whichever is fed, as at start up.
   * @return `false` if the HVS doesn't run, the port asked for or, without
   *         one, either port is not being fed, the firmware's list lies
   *         outside display list memory, or there is no room clear of the
   *         lists and the paired output's region, with the check that refused
   *         each in `LastRefusals()`; `true` once taken over.
   */
  bool Attach(std::optional<unsigned> only = std::nullopt);

  /**
   * @brief Shows a plane from the next frame on.
   *
   * Its line buffer goes clear of the paired output's plane
   * (`PlaneLbmBase()`).
   *
   * @param plane The plane.
   * @return `false` if it can't be shown: before `Attach()`, without room for
   *         its line buffer, or a plane the list can't hold; `true` once its
   *         list is shown.
   */
  bool Show(const Plane &plane);

  [[nodiscard]] unsigned FrameCount() const override;
  void StopChannel() override;
  void StartChannel(const Size &size) override;

private:
  /**
   * @brief A register of the HVS.
   * @param offset Its offset from the HVS's base.
   * @return Its address.
   */
  [[nodiscard]] Mmio Register(std::uint32_t offset) const { return Base() + offset; }

  /**
   * @brief Takes over the running channel feeding a port's output, through
   *        its running pixel valve.
   * @param port `0` for HDMI0, `1` for HDMI1.
   * @return `false` if there is none: its pixel valve doesn't run, no
   *         channel feeds its output, or `ChannelRefusal()` refuses the
   *         channel as stopped or without a size, with the check that refused
   *         noted (`RefusePort()`); `true` once noted.
   */
  bool FindChannel(unsigned port);

  /**
   * @brief Notes the display list words the list on each enabled channel
   *        uses.
   * @return Each list from its first word to its end word; a channel whose
   *         list pointer lies outside display list memory adds nothing.
   */
  [[nodiscard]] MemoryAreas ListsInUse() const;

  /**
   * @brief Where a list ends.
   * @param start Its first word, below `hvs::DlistWords`.
   * @return The first word after its last entry, or the word of an entry of
   *         size `0`; at most `4096`.
   */
  [[nodiscard]] unsigned FirmwareListEnd(unsigned start) const;

  void PointChannelAt(unsigned start) override;

  /// The line buffer of the plane shown last (`Show()`); none, size `0`, at
  /// the start, after a takeover and for a plane that isn't scaled
  /// vertically. The paired output keeps clear of it.
  Area m_PlaneLbm;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_HVS_OUTPUT_HPP_
