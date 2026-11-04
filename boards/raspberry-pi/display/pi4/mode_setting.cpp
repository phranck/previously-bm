/**
 * @file mode_setting.cpp
 * @brief The Pi 4's mode setting: see `mode_setting.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/pi4/mode_setting.hpp"

#include "boards/raspberry-pi/display/pi4/phy_settings.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"

#include <array>

namespace kms {

namespace {

/// The firmware runs a Pi 4 pixel valve at two pixels a clock only: `{2}`,
/// the one choice `HdmiModeSetter::Current()` reads the firmware's mode at.
constexpr std::array<unsigned, 1> kPixelsPerClockTried = {pv::PixelsPerClock};

}  // namespace

std::span<const unsigned> ModeSetter::PixelsPerClockTried() const { return kPixelsPerClockTried; }

bool ModeSetter::PhyCanRun(std::uint64_t tmds_hz) const { return ComputePhy(tmds_hz).has_value(); }

HdmiModeSetter::VideoStop ModeSetter::StopVideoBits() const {
  // HDMI's video enable is cleared a moment after the picture is.
  return {.set = hdmi::VidClearRgb, .clear_after = hdmi::VidEnable};
}

void ModeSetter::PowerDownPhy() {
  const Mmio phy = Wiring().phy;
  Write(phy + hdmi::PhyResetCtl, hdmi::PhyLaneResets);
  Write(phy + hdmi::PhyPowerdownCtl, hdmi::PhyPowerdownReset);
}

void ModeSetter::SetPhy(std::uint64_t tmds_hz) {
  const PhySettings settings = ComputePhy(tmds_hz).value_or(PhySettings{});
  const Mmio phy = Wiring().phy;
  const Mmio rm = Wiring().rm;

  PowerDownPhy();
  Write(phy + hdmi::PhyPowerdownCtl, hdmi::PhyRndgenPowerdown);
  ClearBits(phy + hdmi::PhyResetCtl, hdmi::PhyLaneResets);

  SetBits(rm + hdmi::RmControl, hdmi::RmFreezeCounters | hdmi::RmLoadIntegrator | hdmi::RmFreeRun);
  PutField(phy + hdmi::PhyCalibration1, hdmi::PhyCalibrationLimit, 0);
  PutField(phy + hdmi::PhyCalibration2, hdmi::PhyCalibrationLimit, 0);
  Write(rm + hdmi::RmOffset, settings.rm_offset);
  Write(phy + hdmi::PhyClkDiv, Put(hdmi::PhyVcoDivider, settings.vco_divider));
  Write(phy + hdmi::PhyCalibration4, Put(hdmi::PhyCalibrationStable, hdmi::PhyCalibrationStableValue) |
                                         Put(hdmi::PhyCalibrationHold, hdmi::PhyCalibrationHoldValue));

  Write(phy + hdmi::PhyPllCtl0, hdmi::PllVcoClockEnable | hdmi::PllVcoContinuous | hdmi::PllMash11 |
                                    (settings.vco_high ? hdmi::PllVcoHigh : 0));
  const Mmio ctl1 = phy + hdmi::PhyPllCtl1;
  PutField(ctl1, hdmi::PllCpp, hdmi::PllCppValue);
  PutField(ctl1, hdmi::PllDoublerDelay, hdmi::PllDoublerDelayValue);
  PutField(ctl1, hdmi::PllPostResetSelect, hdmi::PllPostResetSelectValue);
  SetBits(ctl1, hdmi::PllDoublerEnable);
  PutField(rm + hdmi::RmFormat, hdmi::RmFormatShift, hdmi::RmFormatShiftValue);
  PutField(phy + hdmi::PhyPllCfg, hdmi::PhyPllPdiv, hdmi::PhyPllPdivValue);
  Write(phy + hdmi::PhyTmdsClkWordSel, 0);

  Write(phy + hdmi::PhyCtl3, Put(hdmi::PhyIcp, settings.icp) | hdmi::PhyLoopFilter);

  // Outputs TX0, TX1, TX2, clock, each with the drive of the lane wired to
  // it: pre-emphasis and main driver; res_sel; termination (with the VCO's
  // gain).
  const std::array<unsigned, kPhyLanes> lanes = PhyLanes(PortNumber());
  std::uint32_t ctl0 = 0;
  std::uint32_t ctl2 = Put(hdmi::PhyVcoGain, settings.vco_gain);
  for (unsigned output = 0; output < kPhyLanes; output++) {
    const hdmi::PhyOutputFields &fields = hdmi::PhyOutputs.at(output);
    const LaneDrive &drive = settings.lanes.at(lanes.at(output));
    ctl0 |= Put(fields.preemphasis, drive.preemphasis) | Put(fields.main_driver, drive.main_driver);
    ctl2 |= Put(fields.termination, drive.termination);
  }
  Write(phy + hdmi::PhyCtl0, ctl0);
  for (unsigned output = 0; output < kPhyLanes; output++) {
    PutField(phy + hdmi::PhyCtl1, hdmi::PhyOutputs.at(output).res_sel,
             settings.lanes.at(lanes.at(output)).res_sel);
  }
  Write(phy + hdmi::PhyCtl2, ctl2);

  Write(phy + hdmi::PhyChannelSwap, PhyChannelSwap(PortNumber()));

  ClearBits(phy + hdmi::PhyResetCtl, hdmi::PhyPllResetb | hdmi::PhyPllDivResetb);
  SetBits(phy + hdmi::PhyResetCtl, hdmi::PhyPllResetb | hdmi::PhyPllDivResetb);
}

}  // namespace kms
