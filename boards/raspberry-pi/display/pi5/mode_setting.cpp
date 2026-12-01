/**
 * @file mode_setting.cpp
 * @brief The Pi 5's mode setting: see `mode_setting.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi5/mode_setting.hpp"

#include "boards/raspberry-pi/display/pi5/ddc.hpp"
#include "boards/raspberry-pi/display/pi5/phy_settings.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"

#include <array>

namespace kms {

namespace {

/// The firmware runs a pixel valve at one pixel a clock or two: `{1, 2}`,
/// tried in turn until the firmware's timings name a known mode.
constexpr std::array<unsigned, 2> kPixelsPerClockTried = {1, 2};

/// The PHY's PLL takes its reference in MHz: `54`, written to
/// `PLL_REFCLK`.
constexpr std::uint32_t kReferenceMhz = 54;
/// TX0, TX1 and TX2 carry the data lanes, a register each: `3`.
constexpr unsigned kDataLanes = 3;

}  // namespace

std::span<const unsigned> ModeSetter::PixelsPerClockTried() const { return kPixelsPerClockTried; }

void ModeSetter::NoteFirmwarePixelValve(unsigned pixels_per_clock) {
  m_nPpc = pixels_per_clock;
  m_nOddTiming = Read(Wiring().pv + pv::VControl) & pv::OddTiming;
  m_nPipeInit = Read(Wiring().pv + pv::PipeInitCtrl);
  HdmiModeSetter::NoteFirmwarePixelValve(pixels_per_clock);
}

void ModeSetter::WritePixelValveExtras() { Write(Wiring().pv + pv::PipeInitCtrl, m_nPipeInit); }

bool ModeSetter::PhyCanRun(std::uint64_t tmds_hz) const { return ComputePi5Phy(tmds_hz).has_value(); }

HdmiModeSetter::VideoStop ModeSetter::StopVideoBits() const {
  // On the BCM2712 HDMI's video enable stays set; the picture is blanked
  // instead.
  return {.set = hdmi::VidClearRgb | hdmi::VidBlankPixels, .clear_after = 0};
}

std::optional<DisplayEdid> ModeSetter::ReadEdidOverDdc() { return ReadDdcEdid(Ports.at(PortNumber()).ddc); }

void ModeSetter::PowerDownPhy() {
  const Mmio phy = Wiring().phy;
  Write(phy + hdmi::PhyResetCtl, 0);
  Write(phy + hdmi::PhyPowerupCtl, 0);
  Write(phy + hdmi::PhyPllPostKdiv, hdmi::PhyKdivBypass);
}

void ModeSetter::SetPhy(std::uint64_t tmds_hz) {
  const Pi5Phy settings = ComputePi5Phy(tmds_hz).value_or(Pi5Phy{});
  const Mmio phy = Wiring().phy;

  PowerDownPhy();
  Mmio misc = phy + hdmi::PhyPllMisc0;
  for (const std::uint32_t word : PllMisc) {
    Write(misc, word);
    misc = misc + kWordBytes;
  }
  Write(phy + hdmi::PhyPllRefclk, hdmi::PhyRefclkCmos | Put(hdmi::PhyRefclkMhz, kReferenceMhz));
  Write(phy + hdmi::PhyResetCtl, hdmi::PhyResetRun);
  Write(Wiring().rm + hdmi::RmOffset, settings.rm_offset);
  Write(phy + hdmi::PhyPllVcoclkDiv, hdmi::PhyVcoDivEnable | Put(hdmi::PhyVcoDivider, settings.vco_divider));
  Write(phy + hdmi::PhyPllCfg, 0);
  Write(phy + hdmi::PhyPllPostKdiv, hdmi::PhyKdivRun);
  for (unsigned lane = 0; lane < kDataLanes; lane++) {
    Write(phy + (hdmi::PhyCtl0 + kWordBytes * lane), settings.data_lane);
  }
  Write(phy + hdmi::PhyCtlCk, settings.clock_lane);
  Write(phy + hdmi::PhyTmdsClkWordSel, settings.word_select);
  Write(phy + hdmi::PhyPowerupCtl, hdmi::PhyPowerupRun);
  Write(phy + hdmi::PhyPllPowerupCtl, hdmi::PhyPllPowerupOn);
  ClearBits(phy + hdmi::PhyPllResetCtl, hdmi::PhyPllResetb);
  SetBits(phy + hdmi::PhyPllResetCtl, hdmi::PhyPllResetb);
}

}  // namespace kms
