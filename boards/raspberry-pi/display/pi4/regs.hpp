/**
 * @file regs.hpp
 * @brief Addresses and register fields of the BCM2711's display hardware
 *        that the Pi 4's direct display driver uses.
 *
 * The HVS, pixel valves 2 and 4, HDMI0 and HDMI1. What the BCM2711 shares
 * with the BCM2712 is in `hvs_fields.hpp`, `pv_fields.hpp` and
 * `hdmi_fields.hpp`. The Pi 4's HVS (`hvs_output.cpp`), display list
 * (`list_entry.cpp`) and mode setting (`mode_setting.cpp`) use them, and
 * the HDMI sound takes the port table (`board/regs.hpp`).
 *
 * Sources: the BCM2711 device tree (addresses) and the behaviour of the
 * Linux vc4 display driver (registers, fields and values).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_REGS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_REGS_HPP_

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

/// Where the ARM sees the VideoCore's peripherals, in the Pi 4's low
/// peripheral mode: `0xFE000000`.
constexpr std::uintptr_t kPeripherals = 0xFE000000;
/// Where the VideoCore sees them: its bus addresses `0x7Exxxxxx`, from
/// `0x7E000000`.
constexpr std::uint32_t kBusPeripherals = 0x7E000000;

/**
 * @brief The ARM's address of a peripheral register.
 * @param bus The register's bus address, `0x7Exxxxxx`.
 * @return Where the ARM reaches it: `0xFExxxxxx`.
 */
constexpr Mmio FromBus(std::uint32_t bus) { return static_cast<Mmio>(kPeripherals + (bus - kBusPeripherals)); }

/** @brief The BCM2711's HVS (fifth generation). */
namespace hvs {
constexpr std::uint32_t Bus = 0x7E400000;           ///< The HVS's bus address: `0x7E400000`.

constexpr std::uint32_t DispCtrl = 0x00;            ///< `DISPCTRL`, at `0x00`.
/// `DISPCTRL` bit `31`: the HVS runs. Without it `Hvs::Attach()` takes
/// nothing over.
constexpr std::uint32_t DispCtrlEnable = Bit(31);
/// `DISPDITHER`, at `0x14`: its mux field picks output 5's (HDMI1's)
/// channel; HDMI1's `Port::hvs_mux`.
constexpr std::uint32_t DispDither = 0x14;
/// `DISPEOLN`, at `0x18`: its mux field picks output 4's (HDMI0's) channel;
/// HDMI0's `Port::hvs_mux`.
constexpr std::uint32_t DispEoln = 0x18;
/// Bits `31` and `30`: the channel feeding the output, `0` to `2`, or
/// `MuxNone`.
constexpr BitField OutputMux{31, 30};
/// No channel feeds the output: `3`, and `Hvs::FindChannel()` looks at the
/// other port.
constexpr std::uint32_t MuxNone = 3;

/** @brief A per channel register: the first channel's, and the step to the next. */
struct ChannelRegisters {
  std::uint32_t first;           ///< Channel 0's register's offset; no default.
  std::uint32_t stride;          ///< From one channel's to the next, in bytes; no default.
};
/// `DISPLISTx`: the list's start, a word of display list memory: `0x20`,
/// `4` bytes a channel. `Hvs::PointChannelAt()` writes it.
constexpr ChannelRegisters DispList = {.first = 0x20, .stride = 4};
/// `DISPCTRLx`: control: `0x40`, `0x10` a channel.
constexpr ChannelRegisters DispCtrlX = {.first = 0x40, .stride = 0x10};
/// `DISPBKGNDx`: background: `0x44`, `0x10` a channel.
constexpr ChannelRegisters DispBkgndX = {.first = 0x44, .stride = 0x10};
/// `DISPSTATx`: status: `0x48`, `0x10` a channel.
constexpr ChannelRegisters DispStatX = {.first = 0x48, .stride = 0x10};

/**
 * @brief One channel's register.
 * @param registers The register.
 * @param channel The channel, `0` to `2`.
 * @return Its offset from the HVS's base.
 */
constexpr std::uint32_t Of(const ChannelRegisters &registers, unsigned channel) {
  return registers.first + registers.stride * channel;
}

/// `DISPBKGNDx` bit `31`: `BCK2BCK`; cleared as the channel restarts.
constexpr std::uint32_t BkgndBackToBack = Bit(31);
/// `DISPBKGNDx` bit `30`: `INTERLACE`; cleared as the channel restarts.
constexpr std::uint32_t BkgndInterlace = Bit(30);
/// `DISPBKGNDx` bit `29`: `GAMMA`; cleared as the channel restarts.
constexpr std::uint32_t BkgndGamma = Bit(29);
/// `DISPBKGNDx` bit `24`: `FILL`, black wherever no plane is; set as the
/// channel is taken over and restarted.
constexpr std::uint32_t BkgndFill = Bit(24);

constexpr BitField StatMode{31, 30};                ///< `DISPSTATx` bits `31` and `30`: the channel's state.
/// `StatMode`'s running: `2`; only a running channel is taken over.
constexpr std::uint32_t ModeRun = 2;

/** @brief Where a channel's frame count is. */
struct FrameCounter {
  std::uint32_t reg;             ///< The register's offset; no default.
  BitField field;                ///< The count in it, 6 bits; no default.
};
/// The frame counters: channel 0's and 1's in `DISPSTAT1`, at `0x58`, bits
/// `25` to `20` and `19` to `14`; channel 2's in `DISPSTAT2`, at `0x68`, bits
/// `19` to `14`. `Hvs::FrameCount()` reads the taken channel's.
constexpr std::array<FrameCounter, 3> FrameCounters = {{
    {.reg = 0x58, .field = {25, 20}},
    {.reg = 0x58, .field = {19, 14}},
    {.reg = 0x68, .field = {19, 14}},
}};

/// Line buffer memory's words: `61440`, 60 Ki. `Hvs::Show()` refuses a
/// plane whose line buffer, from word `32768` on, would run past it.
constexpr unsigned LbmWords = 60 * 1024;

/// Control 0 bit `12`: `ALPHA_EXPAND`, set as Linux sets it.
constexpr std::uint32_t CtlAlphaExpand = Bit(12);
constexpr std::uint32_t CtlRgbExpand = Bit(11);     ///< Control 0 bit `11`: `RGB_EXPAND`, set as Linux sets it.
/// Position 0 bits `13` to `0`: x on the screen, up to `8191`.
constexpr BitField Pos0X{13, 0};
/// Position 0 bits `27` to `16`: y on the screen, up to `4095`; a plane
/// further down isn't shown.
constexpr BitField Pos0Y{27, 16};
/// The pitch word's bits `15` to `0`: bytes a line, up to `65535`.
constexpr BitField Pitch{15, 0};
}  // namespace hvs

/** @brief Pixel valves 2 (HDMI0) and 4 (HDMI1). */
namespace pv {
/// A Pi 4 pixel valve runs two pixels a clock: `2`. The mode setter divides
/// the horizontal timings by it, and reads the firmware's mode at it only.
constexpr unsigned PixelsPerClock = 2;
}  // namespace pv

/** @brief HDMI0's and HDMI1's registers that only the BCM2711 has. */
namespace hdmi {
/// "hd", which both ports share: bus `0x7EF20000`, holding each port's
/// `VID_CTL` and MAI.
constexpr std::uint32_t HdBus = 0x7EF20000;
/// The DVP block, the HDMI clocks' control: bus `0x7EF00000`. The HDMI sound
/// ungates HDMI1's audio clock there.
constexpr std::uint32_t DvpBus = 0x7EF00000;

/// Where the BCM2711's HDMI registers are, as offsets in a port's core range
/// and, for the two video interface registers, its dvp range. Both ports
/// share it.
constexpr HdmiLayout Layout = {.fifo_ctl = 0x074,
                               .ram_packet_config = 0x0BC,
                               .ram_packet_status = 0x0C4,
                               .crp_cfg = 0x0C8,
                               .cts0 = 0x0CC,
                               .cts1 = 0x0D0,
                               .scheduler_control = 0x0E0,
                               .horza = 0x0E4,
                               .horzb = 0x0E8,
                               .verta0 = 0x0EC,
                               .verta1 = 0x0F4,
                               .vertb0 = 0x0F0,
                               .vertb1 = 0x0F8,
                               .misc_control = 0x100,
                               .deep_color_config1 = 0x170,
                               .gcp_config = 0x178,
                               .gcp_word1 = 0x17C,
                               .hotplug = 0x1A8,
                               .vec_interface_cfg = 0x0EC,
                               .vec_interface_xbar = 0x0F0,
                               .mai_channel_map = 0x09C,
                               .mai_config = 0x0A0,
                               .audio_packet_config = 0x0B8};

// The PHY, from a port's PHY base; ModeSetter::SetPhy() and PowerDownPhy()
// in mode_setting.cpp write all of it.
constexpr std::uint32_t PhyResetCtl = 0x00;          ///< The PHY's `RESET_CTL`, at `0x00`.
constexpr std::uint32_t PhyPllResetb = Bit(5);       ///< `RESET_CTL` bit `5`: the PLL out of reset.
constexpr std::uint32_t PhyPllDivResetb = Bit(4);    ///< `RESET_CTL` bit `4`: the PLL's divider out of reset.
/// `RESET_CTL` bits `3` to `0`: the four lanes in reset, `0x0F`; set as the
/// PHY powers down, cleared as it starts.
constexpr std::uint32_t PhyLaneResets = 0x0F;
constexpr std::uint32_t PhyPowerdownCtl = 0x04;      ///< `POWERDOWN_CTL`, at `0x04`.
/// `POWERDOWN_CTL` bit `10`: what Linux's `vc5_hdmi_reset_phy()` writes; it
/// doesn't name the bit.
constexpr std::uint32_t PhyPowerdownReset = Bit(10);
/// `POWERDOWN_CTL` bit `4`: the random generator powered down; set as the
/// PHY starts, and the HDMI sound clears it while it plays.
constexpr std::uint32_t PhyRndgenPowerdown = Bit(4);
constexpr std::uint32_t PhyCtl0 = 0x08;              ///< `PHY_CTL_0`, at `0x08`: pre-emphasis and main driver.
constexpr std::uint32_t PhyCtl1 = 0x0C;              ///< `PHY_CTL_1`, at `0x0C`: `res_sel`.
constexpr std::uint32_t PhyCtl2 = 0x10;              ///< `PHY_CTL_2`, at `0x10`: termination and the VCO's gain.
constexpr std::uint32_t PhyCtl3 = 0x14;              ///< `PHY_CTL_3`, at `0x14`: charge pump and loop filter.
constexpr std::uint32_t PhyPllCtl0 = 0x1C;           ///< `PLL_CTL_0`, at `0x1C`.
constexpr std::uint32_t PllMash11 = Bit(13);         ///< `PLL_CTL_0` bit `13`: MASH11 mode.
/// `PLL_CTL_0` bit `9`: `VCO_SEL`, the VCO above 4.5 GHz
/// (`PhySettings::vco_high`).
constexpr std::uint32_t PllVcoHigh = Bit(9);
constexpr std::uint32_t PllVcoContinuous = Bit(6);   ///< `PLL_CTL_0` bit `6`: the VCO runs continuously.
constexpr std::uint32_t PllVcoClockEnable = Bit(5);  ///< `PLL_CTL_0` bit `5`: the VCO's clock on.
constexpr std::uint32_t PhyPllCtl1 = 0x20;           ///< `PLL_CTL_1`, at `0x20`.
constexpr BitField PllCpp{27, 16};                   ///< `PLL_CTL_1` bits `27` to `16`: `CPP`.
constexpr std::uint32_t PllCppValue = 0x8A;          ///< `CPP` as Linux sets it: `0x8A`.
/// `PLL_CTL_1` bits `15` and `14`: the frequency doubler's delay.
constexpr BitField PllDoublerDelay{15, 14};
constexpr std::uint32_t PllDoublerDelayValue = 1;    ///< The delay as Linux sets it: `1`.
constexpr std::uint32_t PllDoublerEnable = Bit(13);  ///< `PLL_CTL_1` bit `13`: the frequency doubler on.
constexpr BitField PllPostResetSelect{12, 11};       ///< `PLL_CTL_1` bits `12` and `11`: `POST_RST_SEL`.
constexpr std::uint32_t PllPostResetSelectValue = 3; ///< `POST_RST_SEL` as Linux sets it: `3`.
constexpr std::uint32_t PhyClkDiv = 0x28;            ///< `CLK_DIV`, at `0x28`.
/// `CLK_DIV` bits `15` to `8`: the VCO's divider (`PhySettings::vco_divider`).
constexpr BitField PhyVcoDivider{15, 8};
constexpr std::uint32_t PhyPllCfg = 0x34;            ///< `PLL_CFG`, at `0x34`.
constexpr BitField PhyPllPdiv{3, 0};                 ///< `PLL_CFG` bits `3` to `0`: `PDIV`.
constexpr std::uint32_t PhyPllPdivValue = 1;         ///< `PDIV` as Linux sets it: `1`.
constexpr std::uint32_t PhyTmdsClkWordSel = 0x44;    ///< `TMDS_CLK_WORD_SEL`, at `0x44`, written `0`.
/// `CHANNEL_SWAP`, at `0x4C`: which lane each output carries
/// (`PhyChannelSwap()` in `phy_settings.hpp`).
constexpr std::uint32_t PhyChannelSwap = 0x4C;
/// `PLL_CALIBRATION_CONFIG_1`, at `0x50`: the minimum limit, written `0`.
constexpr std::uint32_t PhyCalibration1 = 0x50;
/// `PLL_CALIBRATION_CONFIG_2`, at `0x54`: the maximum limit, written `0`.
constexpr std::uint32_t PhyCalibration2 = 0x54;
constexpr BitField PhyCalibrationLimit{27, 0};       ///< Bits `27` to `0`: a calibration limit.
constexpr std::uint32_t PhyCalibration4 = 0x5C;      ///< `PLL_CALIBRATION_CONFIG_4`, at `0x5C`.
/// `CALIBRATION_4` bits `31` to `16`: the stable threshold.
constexpr BitField PhyCalibrationStable{31, 16};
/// The stable threshold as Linux sets it: `0xE14`.
constexpr std::uint32_t PhyCalibrationStableValue = 0xE14;
constexpr BitField PhyCalibrationHold{15, 0};        ///< `CALIBRATION_4` bits `15` to `0`: the hold threshold.
/// The hold threshold as Linux sets it: `0xE147`.
constexpr std::uint32_t PhyCalibrationHoldValue = 0xE147;

/// `PHY_CTL_3` bits `5` to `0`: the charge pump current
/// (`PhySettings::icp`).
constexpr BitField PhyIcp{5, 0};
/// `PHY_CTL_3`: the loop filter's settings as Linux sets them: `CP` `1`,
/// `CP1` `1`, `CZ` `3`, `RP` `4` and `RZ` `6`.
constexpr std::uint32_t PhyLoopFilter = Put(BitField{9, 8}, 1) |     // CP
                                        Put(BitField{11, 10}, 1) |   // CP1
                                        Put(BitField{7, 6}, 3) |     // CZ
                                        Put(BitField{19, 17}, 4) |   // RP
                                        Put(BitField{16, 12}, 6);    // RZ

/** @brief One PHY output's driver fields, across `PHY_CTL_0` to `PHY_CTL_2`. */
struct PhyOutputFields {
  BitField preemphasis;          ///< In `PHY_CTL_0`; no default.
  BitField main_driver;          ///< In `PHY_CTL_0`; no default.
  BitField res_sel;              ///< In `PHY_CTL_1`; no default.
  BitField termination;          ///< In `PHY_CTL_2`; no default.
};
/// The outputs TX0, TX1, TX2 and the clock, each with its fields' bits. Each
/// output takes the drive of the lane wired to it (`PhyLanes()`).
constexpr std::array<PhyOutputFields, 4> PhyOutputs = {{
    {.preemphasis = {15, 13}, .main_driver = {12, 8}, .res_sel = {9, 5}, .termination = {7, 4}},
    {.preemphasis = {23, 21}, .main_driver = {20, 16}, .res_sel = {14, 10}, .termination = {11, 8}},
    {.preemphasis = {31, 29}, .main_driver = {28, 24}, .res_sel = {19, 15}, .termination = {15, 12}},
    {.preemphasis = {7, 5}, .main_driver = {4, 0}, .res_sel = {4, 0}, .termination = {3, 0}},
}};
/// `PHY_CTL_2` bits `19` to `16`: the VCO's gain (`PhySettings::vco_gain`).
constexpr BitField PhyVcoGain{19, 16};

// The PHY's rate manager, from a port's rate manager base.
constexpr std::uint32_t RmControl = 0x00;            ///< The rate manager's control, at `0x00`.
constexpr std::uint32_t RmFreezeCounters = Bit(19);  ///< Control bit `19`: the counters frozen.
constexpr std::uint32_t RmLoadIntegrator = Bit(17);  ///< Control bit `17`: the integrator loaded.
constexpr std::uint32_t RmFreeRun = Bit(4);          ///< Control bit `4`: free running.
/// `OFFSET`, at `0x18`: `tmds.hpp`'s `RateManagerOffset()` for the VCO's rate.
constexpr std::uint32_t RmOffset = 0x18;
constexpr std::uint32_t RmFormat = 0x1C;             ///< `FORMAT`, at `0x1C`.
constexpr BitField RmFormatShift{25, 24};            ///< `FORMAT` bits `25` and `24`: the shift.
constexpr std::uint32_t RmFormatShiftValue = 2;      ///< The shift as Linux sets it: `2`.

/// The random generator's power, which HDMI sound switches on while it
/// plays, as Circle does on the Pi 4: `POWERDOWN_CTL`'s bit `4`
/// (`Pi4HdmiSound::PowerPhy`).
constexpr std::optional<RegisterBit> SoundPhyPowerdown =
    RegisterBit{.offset = PhyPowerdownCtl, .bit = PhyRndgenPowerdown};
}  // namespace hdmi

/** @brief How one HDMI port is wired on the BCM2711. */
struct Port {
  PortWiring wiring;             ///< Its HDMI registers, pixel valve, PHY and display.
  /// The HVS register holding which channel feeds it: `DISPEOLN` for HDMI0,
  /// `DISPDITHER` for HDMI1; `0` by default.
  std::uint32_t hvs_mux = 0;
  /// Its pixel valve's FIFO level, which the mode setter writes into
  /// `CONTROL`: `238` for HDMI0, `32` for HDMI1; `0` by default.
  unsigned fifo_level = 0;
};

/// HDMI0's pixel valve's FIFO: `256` bytes, which leaves a level of `238`
/// (`pv::FifoLevelFor()`).
constexpr unsigned kPv2FifoBytes = 256;
/// The FIFO level HDMI1's pixel valve needs: `32`.
constexpr unsigned kPv4FifoLevel = 32;

/// HDMI0 (pixel valve 2, HVS output 4) and HDMI1 (pixel valve 4, HVS
/// output 5), by their bus addresses, their DMA requests `10` and `17`, and
/// the firmware's display IDs `2` and `7`. The HVS, the mode setter and the
/// HDMI sound find a port's registers here.
constexpr std::array<Port, 2> Ports = {{
    {.wiring = {.hdmi = {.core = FromBus(0x7EF00700),
                         .dvp = FromBus(0x7EF00300),
                         .ram = FromBus(0x7EF01B00),
                         .csc = FromBus(0x7EF00200),
                         .vid_ctl = FromBus(hdmi::HdBus) + 0x44,
                         .layout = hdmi::Layout},
                .pv = FromBus(0x7E20A000),
                .phy = FromBus(0x7EF00F00),
                .rm = FromBus(0x7EF00F80),
                .mai = FromBus(hdmi::HdBus) + 0x10,
                .audio_dreq = 10,
                .audio_dreq_d0 = 10,
                .display_id = 2},
     .hvs_mux = hvs::DispEoln,
     .fifo_level = pv::FifoLevelFor(kPv2FifoBytes)},
    {.wiring = {.hdmi = {.core = FromBus(0x7EF05700),
                         .dvp = FromBus(0x7EF05300),
                         .ram = FromBus(0x7EF06B00),
                         .csc = FromBus(0x7EF00280),
                         .vid_ctl = FromBus(hdmi::HdBus) + 0x48,
                         .layout = hdmi::Layout},
                .pv = FromBus(0x7E216000),
                .phy = FromBus(0x7EF05F00),
                .rm = FromBus(0x7EF05F80),
                .mai = FromBus(hdmi::HdBus) + 0x30,
                .audio_dreq = 17,
                .audio_dreq_d0 = 17,
                .display_id = 7},
     .hvs_mux = hvs::DispDither,
     .fifo_level = kPv4FifoLevel},
}};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_REGS_HPP_
