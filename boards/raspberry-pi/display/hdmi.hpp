/**
 * @file hdmi.hpp
 * @brief The steps of setting an HDMI port to a mode that both boards take
 *        the same way, and where a port's registers are.
 *
 * The steps: its timings, the AVI InfoFrame, colour conversion, starting
 * video, HDMI or DVI, the FIFO and the audio clock, and the clocks HDMI
 * runs on. The mode setter (`mode_setter.hpp`) puts them in order around
 * each board's own steps (pixel valve, PHY). The HDMI sound uses the port
 * table and the InfoFrame calls too
 * (`boards/raspberry-pi/sound/hdmi_sound_device.cpp`).
 *
 * Source: the behaviour of the Linux vc4 display driver.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HDMI_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HDMI_HPP_

#include "core/hdmi/video_modes.hpp"
#include "boards/raspberry-pi/display/register_address.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/**
 * @brief Where a board's HDMI registers are.
 *
 * Offsets in a port's core range, except the two video interface
 * registers, which are in its dvp range. Each board's `regs.hpp` fills one
 * for its HDMI block; every field has no default, and each holds the
 * register's offset in bytes.
 */
struct HdmiLayout {
  std::uint32_t fifo_ctl;            ///< FIFO_CTL.
  std::uint32_t ram_packet_config;   ///< RAM_PACKET_CONFIG.
  std::uint32_t ram_packet_status;   ///< RAM_PACKET_STATUS.
  std::uint32_t crp_cfg;             ///< CRP_CFG.
  std::uint32_t cts0;                ///< CTS_0.
  std::uint32_t cts1;                ///< CTS_1.
  std::uint32_t scheduler_control;   ///< SCHEDULER_CONTROL.
  std::uint32_t horza;               ///< HORZA.
  std::uint32_t horzb;               ///< HORZB.
  std::uint32_t verta0;              ///< VERTA0.
  std::uint32_t verta1;              ///< VERTA1.
  std::uint32_t vertb0;              ///< VERTB0.
  std::uint32_t vertb1;              ///< VERTB1.
  std::uint32_t misc_control;        ///< MISC_CONTROL.
  std::uint32_t deep_color_config1;  ///< DEEP_COLOR_CONFIG_1.
  std::uint32_t gcp_config;          ///< GCP_CONFIG.
  std::uint32_t gcp_word1;           ///< GCP_WORD_1.
  std::uint32_t hotplug;             ///< HOTPLUG.
  std::uint32_t vec_interface_cfg;   ///< VEC_INTERFACE_CFG, in the dvp range.
  std::uint32_t vec_interface_xbar;  ///< VEC_INTERFACE_XBAR, in the dvp range.
  std::uint32_t mai_channel_map;     ///< MAI_CHANNEL_MAP.
  std::uint32_t mai_config;          ///< MAI_CONFIG.
  std::uint32_t audio_packet_config; ///< AUDIO_PACKET_CONFIG.
};

/**
 * @brief One port's HDMI ranges, and where its registers are in them.
 *
 * Every address is `Mmio{}` by default; the board's port table gives each.
 */
struct HdmiPort {
  Mmio core{};                   ///< The core range.
  Mmio dvp{};                    ///< The dvp range.
  Mmio ram{};                    ///< The packet RAM, one slot `PacketStride` from the next.
  Mmio csc{};                    ///< The colour conversion's range.
  Mmio vid_ctl{};                ///< The port's `VID_CTL`, in the shared "hd" range.
  HdmiLayout layout{};           ///< Where the registers are in the core and dvp ranges.
};

/** @brief A bit of a register, in one of a port's ranges. */
struct RegisterBit {
  std::uint32_t offset = 0;      ///< The register's offset in the range; `0` by default.
  std::uint32_t bit = 0;         ///< The bit, set, as `Bit()` gives it; `0`, none, by default.
};

/**
 * @brief How one HDMI port is wired on a board, as its port table gives it
 *        (`kms::Ports` in each board's `regs.hpp`).
 *
 * The mode setter takes the port's from it (`HdmiModeSetter::SetPort`), and
 * so does the HDMI sound.
 */
struct PortWiring {
  HdmiPort hdmi;                 ///< Its HDMI registers.
  Mmio pv{};                     ///< The pixel valve that feeds it.
  Mmio phy{};                    ///< Its PHY.
  Mmio rm{};                     ///< Its PHY's rate manager.
  Mmio mai{};                    ///< Its MAI (sound) registers, in the shared "hd" range.
  /// The DMA request that paces its sound: `10` for HDMI0, `17` for HDMI1 on
  /// both boards; `0` by default.
  unsigned audio_dreq = 0;
  /// The same on the BCM2712's D0 stepping: `12` and `13` there, the Pi 4's
  /// as `audio_dreq`; `0` by default. The HDMI sound picks it on a D0.
  unsigned audio_dreq_d0 = 0;
  /// The firmware's ID for the display on it, which the EDID is asked for
  /// with (`ReadDisplayEdid()`); `0` by default.
  std::uint32_t display_id = 0;
};

/**
 * @brief Whether a display is plugged into a port.
 * @param port The port.
 * @return `true` if its `HOTPLUG` says so (`hdmi::HotplugConnected`), `false`
 *         otherwise.
 */
bool DisplayPlugged(const HdmiPort &port);

/**
 * @brief The ports of a port table a display is plugged into, as each
 *        port's `HOTPLUG` says (`DisplayPlugged()`).
 *
 * A read of a status register, which changes nothing on the port.
 * `hdmi_force_hotplug` in `config.txt` doesn't set the bit: it says only
 * whether a display is really there. Both boards' `Hvs::Attach()` call it
 * with their own table; the rest of the kernel calls
 * `kms::PluggedPorts()` in `board/plugged_ports.hpp`.
 *
 * @tparam Count How many ports the table has.
 * @tparam Port A board's port entry, whose `wiring.hdmi` is an `HdmiPort`.
 * @param ports The port table (`kms::Ports` in a board's `regs.hpp`).
 * @return For each port of @p ports, from HDMI0 on, `true` while a display
 *         is plugged into it.
 */
template <std::size_t Count, typename Port>
std::array<bool, Count> PluggedPorts(const std::array<Port, Count> &ports) {
  std::array<bool, Count> plugged{};
  for (std::size_t port = 0; port < Count; ++port) {
    plugged.at(port) = DisplayPlugged(ports.at(port).wiring.hdmi);
  }
  return plugged;
}

/**
 * @brief Sends an InfoFrame from now on, in its packet slot.
 *
 * The slot is switched off and written first. `StartHdmiOrDvi()` sends the
 * AVI InfoFrame this way, the HDMI sound its audio InfoFrame.
 *
 * @param port The port.
 * @param frame The InfoFrame, header first; its type picks the slot
 *        (`PacketSlot()`). Empty sends nothing.
 * @return `false` for an empty frame, or if the slot doesn't switch off or
 *         on within 100 ms (`kPacketTimeout` in `hdmi.cpp`); `true` once it
 *         is sent.
 */
bool WriteInfoFrame(const HdmiPort &port, std::span<const std::uint8_t> frame);

/**
 * @brief Stops sending an InfoFrame.
 * @param port The port.
 * @param type The InfoFrame's type, which picks its slot.
 * @return `false` if its slot doesn't switch off within 100 ms; `true` once
 *         it is off.
 */
bool StopInfoFrame(const HdmiPort &port, std::uint8_t type);

/**
 * @brief Raises the clocks HDMI runs on, if they are below what a TMDS rate
 *        needs; a clock already fast enough is left.
 *
 * The state machine's clock runs 1 % above the TMDS rate, but no slower than
 * 120 MHz (`hdmi::HsmMinHz`); the BVB clock at 300 MHz above 297 MHz, 150 MHz
 * above 148.5 MHz, else 75 MHz (`kBvbSteps` in `hdmi.cpp`).
 *
 * @param tmds_hz The TMDS character rate, in Hz: the mode's pixel clock.
 */
void RaiseHdmiClocks(std::uint64_t tmds_hz);

/**
 * @brief Writes a mode's timings, before the pixel valve's, with 8 bits a
 *        colour, no pixel repetition, and the general control packet that
 *        turns sound and picture on.
 * @param port The port.
 * @param timing The mode.
 */
void WriteHdmiTimings(const HdmiPort &port, const Timing &timing);

/**
 * @brief Writes the colour conversion's rows for RGB.
 * @param port The port.
 * @param limited `true` for limited range (16 to 235), which the mode
 *        setter asks for an HDMI sink; `false` for full range, for a DVI
 *        one.
 */
void WriteCscRows(const HdmiPort &port, bool limited);

/**
 * @brief Switches the colour conversion on, with the rows written
 *        (`hdmi::CscModeCustom`).
 * @param port The port.
 */
void EnableCsc(const HdmiPort &port);

/**
 * @brief Feeds the video interface RGB (`hdmi::XbarRgb`).
 * @param port The port.
 */
void FeedRgb(const HdmiPort &port);

/**
 * @brief Video on, unblanked, with a mode's sync polarities: a negative
 *        sync is active low.
 * @param port The port.
 * @param timing The mode.
 */
void StartVideo(const HdmiPort &port, const Timing &timing);

/**
 * @brief HDMI mode with the AVI InfoFrame for an HDMI sink, DVI otherwise.
 * @param port The port.
 * @param hdmi_sink `true` if the display is an HDMI sink, as its EDID says;
 *        `false` for DVI, which sends no packets.
 * @param saved_packets `RAM_PACKET_CONFIG` before the mode change: the
 *        packets being sent then (the audio InfoFrame) are sent again; the
 *        AVI InfoFrame is written anew.
 * @param timing The mode, for the AVI InfoFrame.
 * @return `false` if HDMI or DVI mode doesn't start within 1 s
 *         (`kHdmiModeTimeout`), or the AVI InfoFrame doesn't go out;
 *         `true` otherwise.
 */
bool StartHdmiOrDvi(const HdmiPort &port, bool hdmi_sink, std::uint32_t saved_packets,
                    const Timing &timing);

/**
 * @brief Recentres the FIFO between the pixel valve and HDMI: twice, 1 ms
 *        apart (`kRecenterSettle`).
 * @param port The port.
 * @return `false` if it isn't recentred within 10 ms (`kRecenterTimeout`);
 *         `true` once it is.
 */
bool RecenterFifo(const HdmiPort &port);

/** @brief The audio clock's CTS written, and the one before. */
struct CtsChange {
  std::uint32_t cts;             ///< The CTS written; no default.
  std::uint32_t was;             ///< The CTS before; no default. The log hears of a change.
};

/**
 * @brief Writes the audio clock regeneration's CTS for a mode's pixel clock,
 *        to both CTS registers.
 * @param port The port.
 * @param timing The mode, whose pixel clock is the TMDS rate.
 * @param sample_rate The sound's samples a second; `0` for none.
 * @return The CTS written and the one before; `std::nullopt` without a
 *         sample rate or before the sound has set up its N
 *         (`hdmi::CrpExternalCts` clear), and nothing is written then.
 */
std::optional<CtsChange> UpdateAudioClock(const HdmiPort &port, const Timing &timing,
                                          unsigned sample_rate);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_HDMI_HPP_
