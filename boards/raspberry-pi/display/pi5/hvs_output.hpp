/**
 * @file hvs_output.hpp
 * @brief The Pi 5 direct display driver's use of the BCM2712's HVS.
 *
 * Finds the channel that feeds the HDMI port in use, and shows planes on it
 * through display lists of its own (`hvs_channel.hpp`), scaled by the HVS
 * with filter kernels of its own.
 *
 * The firmware's live lists (on every channel) are read first, so that
 * its own display list words, prefetch buffer and line buffer stay clear
 * of the memory they use.
 *
 * With a picture on each HDMI output there are two, one for each channel,
 * paired (`Pair()`): each keeps its list region, prefetch handle, prefetch
 * buffer and line buffer clear of the other's, so the planes never overlap.
 * Host tests in `pi5/pi5_display_test.cpp` cover the split
 * (`MemoryAreas::FindFree()`, `MemoryAreas::FirstClear()`,
 * `HighestFreeHandle()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_HVS_OUTPUT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_HVS_OUTPUT_HPP_

#include "boards/raspberry-pi/display/pi5/list_entry.hpp"
#include "boards/raspberry-pi/display/pi5/memory_areas.hpp"
#include "boards/raspberry-pi/display/pi5/regs.hpp"
#include "boards/raspberry-pi/display/hvs_channel.hpp"
#include "core/hdmi/video_modes.hpp"

#include <cstdint>
#include <optional>

namespace kms {

/** @brief The BCM2712's HVS, and the channel the picture is shown on. */
class Hvs final : public HvsChannel {
public:
  /**
   * @brief The HVS at bus `0x7C580000`, nothing taken over yet, with room
   *        noted for `4096` list words, `1024` prefetch units and `1024` line
   *        buffer blocks.
   */
  Hvs();
  Hvs(const Hvs &) = delete;
  Hvs &operator=(const Hvs &) = delete;
  Hvs(Hvs &&) = delete;
  Hvs &operator=(Hvs &&) = delete;
  /** @brief Unpairs it from the other output's, if paired (`Pair()`). */
  ~Hvs();

  /**
   * @brief Pairs it with the HVS of the other HDMI output, both ways.
   *
   * From then on each takes its list region and prefetch handle clear of the
   * other's as it is taken over (`Attach()`, `AttachCold()`), and its
   * prefetch buffer and line buffer clear of the other's plane as it shows
   * one (`Show()`). Called before either is taken over
   * (`DisplayCore::PairHvs()`); a later pairing replaces an earlier one.
   *
   * @param other The other output's, not this one; it outlives the pairing
   *        or unpairs as it goes (`~Hvs()`).
   */
  void Pair(Hvs &other);

  /**
   * @brief Takes over the running channel feeding a port: the one asked for,
   *        or else a port with a display plugged in, else HDMI0, else HDMI1
   *        (`TakePort()`).
   *
   * The firmware's lists on every enabled channel are read for the memory
   * they use; the kernel's region goes at the first of `ListRegion::kBases`
   * clear of them and of the paired output's region (`Pair()`), its plane
   * takes the highest prefetch handle they and the paired output leave, and
   * the channel's background is filled black.
   *
   * @param only The port to take, `0` for HDMI0 or `1` for HDMI1, as a
   *        display plugged into it asks for (`Pi4Video::TakeDisplays()`);
   *        `std::nullopt`, the default, for whichever is fed, as at start up.
   * @return `false` for a stepping other than C or D, an HVS that doesn't
   *         run, if the port asked for or, without one, either port is not
   *         being fed, or if there is no room clear of the firmware's lists
   *         or no prefetch handle free; `true` once taken over.
   */
  bool Attach(std::optional<unsigned> only = std::nullopt);

  /**
   * @brief Takes over the channel of a port nothing feeds, for the kernel
   *        to start it.
   *
   * The firmware starts no port without a display at boot, so a display
   * plugged in later finds its channel and pixel valve stopped. The memory
   * goes as for `Attach()`, clear of the lists on every enabled channel;
   * there is no firmware list on this one, so `Restore()` shows the
   * background. The channel's size is `0` by `0` until the mode setter
   * starts it (`HdmiModeSetter::Start`).
   *
   * @param port `0` for HDMI0, `1` for HDMI1.
   * @return `false` for a stepping other than C or D, an HVS that doesn't
   *         run, HDMI1 while its channel goes elsewhere, or if there is no
   *         room clear of the firmware's lists or no prefetch handle free;
   *         `true` once taken over.
   */
  bool AttachCold(unsigned port);

  /**
   * @brief The HVS's stepping.
   * @return `true` for stepping D, `false` for C, and before `Attach()`. The
   *         channel registers, control 0 and control 2 differ by it.
   */
  [[nodiscard]] bool SteppingD() const { return m_bD; }

  /**
   * @brief The first pixel of the firmware's plane on the channel.
   * @return Its address as the HVS reads it; `0` if there was none.
   *         `Display::Attached` compares it with the framebuffer's ARM
   *         address.
   */
  [[nodiscard]] std::uint64_t FirmwareAddress() const { return m_nFirmwareAddress; }

  /**
   * @brief The pitch of the firmware's plane on the channel.
   * @return Its bytes a line; `0` if there was none.
   */
  [[nodiscard]] unsigned FirmwarePitch() const { return m_nFirmwarePitch; }

  /**
   * @brief Shows a plane from the next frame on.
   *
   * Its prefetch buffer and line buffer go at the highest free stretch clear
   * of the firmware's lists and of the paired output's plane
   * (`MemoryAreas::FindFree()`).
   *
   * @param plane The plane.
   * @return `false` if it can't be shown, before `Attach()`, or there is no
   *         room for it; `true` once its list is shown.
   */
  bool Show(const Plane &plane);

  [[nodiscard]] unsigned FrameCount() const override;
  void StopChannel() override;
  void StartChannel(const Size &size) override;

private:
  /**
   * @brief Where a channel's registers start.
   * @param channel The channel, `0` to `2`.
   * @return Its `CTRL0`'s address, by this stepping's layout.
   */
  [[nodiscard]] Mmio ChannelBase(unsigned channel) const;

  /**
   * @brief Where this stepping's channel registers are.
   * @return Their layout: `ChannelsD` on stepping D, else `ChannelsC`.
   */
  [[nodiscard]] const hvs::ChannelLayout &Layout() const { return hvs::Channels(m_bD); }

  /**
   * @brief Notes the HVS's stepping, and whether it runs.
   * @return `false` for a stepping other than C or D, or if `CONTROL`'s
   *         enable is clear; `true` otherwise.
   */
  bool ReadStepping();

  /**
   * @brief Takes the kernel's memory clear of the firmware's lists on every
   *        enabled channel and of the paired output's: its region at the
   *        first of `ListRegion::kBases` clear of them, the highest prefetch
   *        handle they leave; and fills the channel's background black.
   * @param firmware_list The firmware's list on the channel taken over, its
   *        first word, for `Restore()`; `std::nullopt` if it runs none.
   * @return `false` if there is no room or no prefetch handle free; `true`
   *         once taken.
   */
  bool ClaimMemory(std::optional<std::uint32_t> firmware_list);

  /**
   * @brief Takes over the running channel feeding a port, through its
   *        running pixel valve.
   * @param port `0` for HDMI0, `1` for HDMI1.
   * @return `false` if there is none: its pixel valve doesn't run, channel 1
   *         goes elsewhere, or the channel doesn't run; `true` once noted.
   */
  bool FindChannel(unsigned port);

  /**
   * @brief Whether a channel runs; may hold the core up to 100 ms
   *        (`kRunCheck` in `hvs_output.cpp`).
   * @param channel The channel, `0` to `2`.
   * @return `true` if it is enabled, not off, and its frame count moves
   *         within 100 ms; `false` otherwise.
   */
  [[nodiscard]] bool ChannelRunning(unsigned channel) const;

  /**
   * @brief Notes the memory the live list on a channel uses: its words, and
   *        each entry's prefetch handle, prefetch units and line buffer
   *        blocks. The first entry on the channel taken over gives the
   *        firmware's plane's address and pitch.
   * @param channel The channel, `0` to `2`.
   */
  void NoteFirmwareList(unsigned channel);

  void PointChannelAt(unsigned start) override;

  bool m_bD = false;                     ///< Stepping D rather than C; `false` at the start.
  /// The firmware's plane's first pixel, as the HVS reads it; `0` at the
  /// start and without one.
  std::uint64_t m_nFirmwareAddress = 0;
  unsigned m_nFirmwarePitch = 0;         ///< The firmware's plane's pitch; `0` at the start.
  MemoryAreas m_ListAreas;               ///< Display list words the firmware's lists use.
  /// Prefetch handles they use, one bit each, bit `n` for handle `n`; `0` at
  /// the start.
  std::uint32_t m_nUpmHandlesUsed = 0;
  MemoryAreas m_UpmAreas;                ///< Prefetch units they use.
  MemoryAreas m_LbmAreas;                ///< Line buffer blocks they use.
  /// The handle of its prefetch buffer, `0` to `31`, the highest free; `0` at
  /// the start.
  unsigned m_nUpmHandle = 0;
  /// The other HDMI output's HVS, whose memory this one keeps clear of
  /// (`Pair()`); `nullptr` at the start and while there is none.
  Hvs *m_pOther = nullptr;
  /// The prefetch units of the plane shown last (`Show()`); none, size `0`,
  /// at the start and after a takeover. The paired output keeps clear of
  /// them.
  Area m_PlaneUpm;
  /// Its line buffer blocks; none at the start, after a takeover and for a
  /// plane that isn't scaled. The paired output keeps clear of them.
  Area m_PlaneLbm;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_HVS_OUTPUT_HPP_
