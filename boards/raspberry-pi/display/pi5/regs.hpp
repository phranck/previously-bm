/**
 * @file regs.hpp
 * @brief Addresses and register fields of the BCM2712's display hardware
 *        that the Pi 5's direct display driver uses.
 *
 * The HVS (sixth generation, in its C and D steppings), pixel valves 0 and
 * 1, HDMI0 and HDMI1 and their PHYs. What the BCM2712 shares with the
 * BCM2711 is in `hvs_fields.hpp`, `pv_fields.hpp` and `hdmi_fields.hpp`.
 * The Pi 5's HVS (`hvs_output.cpp`), display list (`list_entry.cpp`) and
 * mode setting (`mode_setting.cpp`) use them, and the HDMI sound takes the
 * port table (`board/regs.hpp`).
 *
 * Sources: the BCM2712 device tree (addresses) and the behaviour of the
 * Linux vc4 display driver (registers, fields and values).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_REGS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_REGS_HPP_

#include "core/bits/bits.hpp"
#include "boards/raspberry-pi/display/hdmi.hpp"
#include "boards/raspberry-pi/display/hdmi_fields.hpp"
#include "boards/raspberry-pi/display/hvs_fields.hpp"
#include "boards/raspberry-pi/display/pv_fields.hpp"
#include "boards/raspberry-pi/display/register_address.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace kms {

/// The ARM sees the display blocks' bus addresses (`0x7Cxxxxxx`, and the
/// DDC controllers' `0x7Dxxxxxx`) at `0x10_7xxxxxxx`: `0x1000000000` added.
constexpr std::uint64_t kPeripherals = 0x1000000000ULL;

/**
 * @brief The ARM's address of a display register.
 * @param bus The register's bus address, `0x7Cxxxxxx` or `0x7Dxxxxxx`.
 * @return Where the ARM reaches it: `0x10_7Cxxxxxx` or `0x10_7Dxxxxxx`.
 */
constexpr Mmio FromBus(std::uint32_t bus) { return static_cast<Mmio>(kPeripherals + bus); }

/** @brief The BCM2712's HVS (sixth generation). */
namespace hvs {
constexpr std::uint32_t Bus = 0x7C580000;           ///< The HVS's bus address: `0x7C580000`.

constexpr std::uint32_t Version = 0x000;            ///< `VERSION`, at `0x000`.
constexpr BitField VersionNumber{7, 0};             ///< `VERSION` bits `7` to `0`: the stepping.
/// Stepping C: `0x53`, whose channel registers are `ChannelsC`.
constexpr std::uint32_t VersionC = 0x53;
/// Stepping D: `0x54`, whose channel registers are `ChannelsD`. Any other
/// version isn't taken over.
constexpr std::uint32_t VersionD = 0x54;

constexpr std::uint32_t Control = 0x020;            ///< `CONTROL`, at `0x020`.
/// `CONTROL` bit `31`: the HVS runs; without it `Hvs::Attach()` takes nothing
/// over.
constexpr std::uint32_t ControlEnable = Bit(31);
/// `CONTROL` bits `13` and `12`: where channel 1 goes; `0` is pixel valve 1,
/// and any other value keeps HDMI1 from being taken as fed by it.
constexpr BitField ControlDsp1{13, 12};

/**
 * @brief Where a stepping's per channel registers are.
 *
 * `CTRL0` at the channel's base, the others after it, at offsets that
 * differ between the steppings. Every field has no default.
 */
struct ChannelLayout {
  std::uint32_t first;           ///< Channel 0's `CTRL0`, from the HVS's base.
  std::uint32_t stride;          ///< From one channel's to the next, in bytes.
  /// `LPTRS`, from the channel's base: the list taken from the next frame,
  /// which `Hvs::PointChannelAt()` writes.
  std::uint32_t lptrs;
  std::uint32_t status;          ///< `STATUS`, from the channel's base: frame count and state.
  /// `DL`, from the channel's base: the list being shown, which the firmware's
  /// lists are found by.
  std::uint32_t dl;
};
/// Stepping C's channel registers: from `0x030`, `0x20` a channel, `LPTRS` at
/// `0x0C`, `STATUS` at `0x14`, `DL` at `0x18`.
constexpr ChannelLayout ChannelsC = {.first = 0x030, .stride = 0x20, .lptrs = 0x0C, .status = 0x14, .dl = 0x18};
/// Stepping D's channel registers: from `0x100`, `0x40` a channel, `LPTRS` at
/// `0x10`, `STATUS` at `0x18`, `DL` at `0x1C`.
constexpr ChannelLayout ChannelsD = {.first = 0x100, .stride = 0x40, .lptrs = 0x10, .status = 0x18, .dl = 0x1C};

/**
 * @brief Where a stepping's channel registers are.
 * @param stepping_d `true` for stepping D, `false` for C.
 * @return Their layout.
 */
constexpr const ChannelLayout &Channels(bool stepping_d) { return stepping_d ? ChannelsD : ChannelsC; }
/// The HVS's channels: `3`, each of whose running lists is read for the
/// memory it uses.
constexpr unsigned ChannelCount = 3;
constexpr std::uint32_t Ctrl0 = 0x00;               ///< `CTRL0`, from the channel's base: `0x00`.
constexpr std::uint32_t Ctrl1 = 0x04;               ///< `CTRL1`, from the channel's base: `0x04`.

/// `CTRL1` bit `8`: black wherever no plane is; set as the channel is taken
/// over and restarted.
constexpr std::uint32_t Ctrl1BackgroundFill = Bit(8);
/// `CTRL1` bit `0`: interlaced; cleared as the channel restarts.
constexpr std::uint32_t Ctrl1Interlace = Bit(0);

/// `STATUS` bits `21` to `16`: the frame count, `0` to `63`.
constexpr BitField StatFrame{21, 16};
constexpr BitField StatMode{14, 13};                ///< `STATUS` bits `14` and `13`: the channel's state.
/// `StatMode`'s off: `0`; such a channel isn't taken as running.
constexpr std::uint32_t ModeDisabled = 0;

/// `LPTRS` and `DL` bits `11` to `0`: a display list's start, in words, `0` to
/// `4095`.
constexpr BitField List{11, 0};

/// Prefetch memory's handles: `32`. The kernel's plane takes the highest one
/// the firmware's lists don't use.
constexpr unsigned UpmHandles = 32;
/// Prefetch memory's units: `1024`, of `UpmUnitBytes` each.
constexpr unsigned UpmUnits = 1024;
/// One prefetch unit's bytes: `256`.
constexpr unsigned UpmUnitBytes = 256;
/// Line buffer memory's blocks: `1024`, of `128` words each.
constexpr unsigned LbmBlocks = 1024;

/// Control 0 bits `19` and `18` (stepping D): where alpha comes from.
constexpr BitField CtlAlphaMask{19, 18};
/// `CtlAlphaMask`'s fixed alpha of control 2: `3`.
constexpr std::uint32_t AlphaMaskFixed = 3;
/// Position 0 bits `12` to `0`: x on the screen, up to `8191`.
constexpr BitField Pos0X{12, 0};
/// Position 0 bits `28` to `16`: y on the screen, up to `8191`.
constexpr BitField Pos0Y{28, 16};
/// Control 2 bit `29` (stepping D): premultiplied alpha.
constexpr std::uint32_t Ctl2Premultiplied = Bit(29);
/// Control 2 on stepping C: fixed alpha, opaque (`Ctl2FixedOpaque`).
constexpr std::uint32_t Ctl2FixedC = Ctl2FixedOpaque;
/// Control 2 on stepping D: the fixed alpha control 0 chose, opaque and
/// premultiplied, as Linux sets it.
constexpr std::uint32_t Ctl2FixedD = Ctl2Premultiplied | Put(Ctl2Alpha, AlphaOpaque);

/// Pointer 0 bits `28` to `16`: the prefetch base, in 256-byte units, up to
/// `8191`.
constexpr BitField Ptr0UpmBase{28, 16};
/// Pointer 0 bits `14` to `10`: the prefetch handle, `0` to `31`.
constexpr BitField Ptr0UpmHandle{14, 10};
/// Pointer 0 bits `9` and `8`: the prefetch buffer's lines; `0` stands for
/// `2`, the one written.
constexpr BitField Ptr0UpmLines{9, 8};
/// Pointer 0 bits `7` to `0`: the address's bits 39:32, so an address has 40
/// bits.
constexpr BitField Ptr0Address{7, 0};
/// Pointer 2 bits `16` to `0`: bytes a line, up to `131071`.
constexpr BitField Pitch{16, 0};
/// The prefetch buffer holds two lines: `2`, which `UpmUnitsFor()` counts.
constexpr unsigned UpmLines = 2;
}  // namespace hvs

/** @brief Pixel valves 0 (HDMI0) and 1 (HDMI1). */
namespace pv {
/// The pixels a clock if the firmware's mode can't be read: `1`; mode
/// changes keep the firmware's choice (`ModeSetter::NoteFirmwarePixelValve`).
constexpr unsigned PixelsPerClock = 1;
/// The pixel valve's FIFO: `64` bytes.
constexpr unsigned FifoBytes = 64;
/// The FIFO level: `46`, the FIFO less the HVS's latency, which the mode
/// setter writes into `CONTROL`.
constexpr unsigned FifoLevel = FifoLevelFor(FifoBytes);

/// `V_CONTROL` bit `29`: odd timing, with one pixel a clock. Set unless the
/// firmware's pixel valve had it clear, which is then kept.
constexpr std::uint32_t OddTiming = Bit(29);

constexpr std::uint32_t PipeInitCtrl = 0x94;        ///< `PIPE_INIT_CTRL`, at `0x94`.
constexpr BitField PipeInitWidth{11, 8};            ///< `PIPE_INIT_CTRL` bits `11` to `8`: width.
constexpr BitField PipeInitIdle{7, 4};              ///< `PIPE_INIT_CTRL` bits `7` to `4`: idle.
constexpr std::uint32_t PipeInitEnable = Bit(0);    ///< `PIPE_INIT_CTRL` bit `0`: enable.
/// `PIPE_INIT_CTRL` as Linux sets it, if the firmware's can't be read:
/// width `1`, idle `1`, enabled, `0x111`. The firmware's own value is kept
/// once read.
constexpr std::uint32_t PipeInit = Put(PipeInitWidth, 1) | Put(PipeInitIdle, 1) | PipeInitEnable;
}  // namespace pv

/** @brief HDMI0's and HDMI1's registers that only the BCM2712 has. */
namespace hdmi {
/// "hd", which both ports share: bus `0x7C720000`, holding each port's
/// `VID_CTL` and MAI.
constexpr std::uint32_t HdBus = 0x7C720000;
/// The DVP block, the HDMI clocks' control: bus `0x7C700000`. The HDMI sound
/// ungates HDMI1's audio clock there.
constexpr std::uint32_t DvpBus = 0x7C700000;

/// Where the BCM2712's HDMI registers are, as offsets in a port's core range
/// and, for the two video interface registers, its dvp range. Both ports
/// share it.
constexpr HdmiLayout Layout = {.fifo_ctl = 0x07C,
                               .ram_packet_config = 0x0C4,
                               .ram_packet_status = 0x0CC,
                               .crp_cfg = 0x0D0,
                               .cts0 = 0x0D4,
                               .cts1 = 0x0D8,
                               .scheduler_control = 0x0E8,
                               .horza = 0x0EC,
                               .horzb = 0x0F0,
                               .verta0 = 0x0F4,
                               .verta1 = 0x100,
                               .vertb0 = 0x0F8,
                               .vertb1 = 0x104,
                               .misc_control = 0x114,
                               .deep_color_config1 = 0x18C,
                               .gcp_config = 0x194,
                               .gcp_word1 = 0x198,
                               .hotplug = 0x1C8,
                               .vec_interface_cfg = 0x0F0,
                               .vec_interface_xbar = 0x0F4,
                               .mai_channel_map = 0x0A4,
                               .mai_config = 0x0A8,
                               .audio_packet_config = 0x0C0};

// The PHY, from a port's PHY base; ModeSetter::SetPhy() and PowerDownPhy()
// in mode_setting.cpp write all of it.
constexpr std::uint32_t PhyResetCtl = 0x000;        ///< The PHY's `RESET_CTL`, at `0x000`; `0` powers down.
constexpr std::uint32_t PhyResetRun = 0x7F;         ///< `RESET_CTL` as Linux sets it to run: `0x7F`.
constexpr std::uint32_t PhyPowerupCtl = 0x004;      ///< `POWERUP_CTL`, at `0x004`; `0` powers down.
/// `POWERUP_CTL` as Linux sets it to run: bits `8`, `7`, `6` and `3` to `0`,
/// `0x1CF`.
constexpr std::uint32_t PhyPowerupRun = Bit(8) | Bit(7) | Bit(6) | Bit(3) | Bit(2) | Bit(1) | Bit(0);
/// TX0's driver at `0x008`, then TX1's and TX2's, a word apart; each takes
/// `Pi5Phy::data_lane`.
constexpr std::uint32_t PhyCtl0 = 0x008;
/// The clock lane's driver, at `0x014`; it takes `Pi5Phy::clock_lane`.
constexpr std::uint32_t PhyCtlCk = 0x014;
constexpr std::uint32_t PhyPllRefclk = 0x01C;       ///< `PLL_REFCLK`, at `0x01C`.
constexpr std::uint32_t PhyRefclkCmos = Bit(13);    ///< `PLL_REFCLK` bit `13`: a CMOS reference.
/// `PLL_REFCLK` bits `9` to `0`: the reference in MHz, written `54`.
constexpr BitField PhyRefclkMhz{9, 0};
constexpr std::uint32_t PhyPllPostKdiv = 0x028;     ///< `PLL_POST_KDIV`, at `0x028`.
/// `PLL_POST_KDIV` bit `4`: bypassed, while powered down.
constexpr std::uint32_t PhyKdivBypass = Bit(4);
/// `PLL_POST_KDIV` as Linux sets it to run: bits `3` and `2` `2`, bits `1` and
/// `0` `1`, `0x9`.
constexpr std::uint32_t PhyKdivRun = Put(BitField{3, 2}, 2) | Put(BitField{1, 0}, 1);
constexpr std::uint32_t PhyPllVcoclkDiv = 0x02C;    ///< `PLL_VCOCLK_DIV`, at `0x02C`.
constexpr std::uint32_t PhyVcoDivEnable = Bit(10);  ///< `PLL_VCOCLK_DIV` bit `10`: the divider on.
/// `PLL_VCOCLK_DIV` bits `9` to `0`: the VCO's divider (`Pi5Phy::vco_divider`).
constexpr BitField PhyVcoDivider{9, 0};
constexpr std::uint32_t PhyPllCfg = 0x044;          ///< `PLL_CFG`, at `0x044`, written `0`.
/// `TMDS_CLK_WORD_SEL`, at `0x054`: `Pi5Phy::word_select`, `0`.
constexpr std::uint32_t PhyTmdsClkWordSel = 0x054;
/// `PLL_MISC_0`, at `0x060`, followed by `MISC_1` to `MISC_8` a word apart;
/// they take `PllMisc`.
constexpr std::uint32_t PhyPllMisc0 = 0x060;
constexpr std::uint32_t PhyPllResetCtl = 0x190;     ///< `PLL_RESET_CTL`, at `0x190`.
/// `PLL_RESET_CTL` bit `0`: the PLL out of reset; cleared and set again as
/// the last step.
constexpr std::uint32_t PhyPllResetb = Bit(0);
constexpr std::uint32_t PhyPllPowerupCtl = 0x194;   ///< `PLL_POWERUP_CTL`, at `0x194`.
constexpr std::uint32_t PhyPllPowerupOn = 1;        ///< `PLL_POWERUP_CTL`: powered up, `1`.

/// The rate manager's `OFFSET`, at `0x018`: `tmds.hpp`'s
/// `RateManagerOffset()` for the VCO's rate.
constexpr std::uint32_t RmOffset = 0x018;

/// The BCM2712's PHY has no power control for HDMI sound (Circle leaves it
/// on the Pi 5): none, so `Pi4HdmiSound::PowerPhy` does nothing here.
constexpr std::optional<RegisterBit> SoundPhyPowerdown{};
}  // namespace hdmi

/** @brief How one HDMI port is wired on the BCM2712. */
struct Port {
  PortWiring wiring;             ///< Its HDMI registers, pixel valve, PHY and display.
  /// The HVS channel that feeds it: `0` for HDMI0, `1` for HDMI1; `0` by
  /// default.
  unsigned channel = 0;
  /// Its DDC bus's I2C controller, which `ReadDdcEdid()` reads the display's
  /// EDID through; `Mmio{}` by default.
  Mmio ddc{};
};

/// HDMI0 (HVS channel 0, pixel valve 0) and HDMI1 (HVS channel 1, pixel
/// valve 1), by their bus addresses, their DMA requests `10` and `17`, or `12`
/// and `13` on the D0 stepping, the firmware's display IDs `2` and `7`, and
/// their DDC controllers at `0x7D508200` and `0x7D508280`.
/// The HVS, the mode setter and the HDMI sound find a port's registers here.
constexpr std::array<Port, 2> Ports = {{
    {.wiring = {.hdmi = {.core = FromBus(0x7C701400),
                         .dvp = FromBus(0x7C701000),
                         .ram = FromBus(0x7C703800),
                         .csc = FromBus(0x7C700100),
                         .vid_ctl = FromBus(hdmi::HdBus) + 0x44,
                         .layout = hdmi::Layout},
                .pv = FromBus(0x7C410000),
                .phy = FromBus(0x7C701D00),
                .rm = FromBus(0x7C702000),
                .mai = FromBus(hdmi::HdBus) + 0x10,
                .audio_dreq = 10,
                .audio_dreq_d0 = 12,
                .display_id = 2},
     .channel = 0,
     .ddc = FromBus(0x7D508200)},
    {.wiring = {.hdmi = {.core = FromBus(0x7C706400),
                         .dvp = FromBus(0x7C706000),
                         .ram = FromBus(0x7C708800),
                         .csc = FromBus(0x7C700180),
                         .vid_ctl = FromBus(hdmi::HdBus) + 0x48,
                         .layout = hdmi::Layout},
                .pv = FromBus(0x7C411000),
                .phy = FromBus(0x7C706D00),
                .rm = FromBus(0x7C707000),
                .mai = FromBus(hdmi::HdBus) + 0x30,
                .audio_dreq = 17,
                .audio_dreq_d0 = 13,
                .display_id = 7},
     .channel = 1,
     .ddc = FromBus(0x7D508280)},
}};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_REGS_HPP_
