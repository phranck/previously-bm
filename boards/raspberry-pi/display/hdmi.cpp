/**
 * @file hdmi.cpp
 * @brief The shared HDMI steps: see `hdmi.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/hdmi.hpp"

#include "core/hdmi/audio_clock.hpp"
#include "boards/raspberry-pi/display/clock.hpp"
#include "boards/raspberry-pi/display/firmware.hpp"
#include "boards/raspberry-pi/display/hdmi_fields.hpp"
#include "core/hdmi/infoframe.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"

#include <algorithm>
#include <array>

namespace kms {

namespace {

using std::chrono::milliseconds;

/// The longest a packet slot takes to switch: 100 ms, holding the core.
/// Past it `WriteInfoFrame()` and `StopInfoFrame()` answer `false`.
constexpr milliseconds kPacketTimeout{100};
/// The longest HDMI or DVI mode takes to start: 1 s. Past it the mode
/// change counts as failed, and the mode setter goes back to the old mode.
constexpr milliseconds kHdmiModeTimeout{1000};
/// The pause between the two recentrings: 1 ms.
constexpr milliseconds kRecenterSettle{1};
/// The longest the FIFO takes to recentre: 10 ms; past it the mode change
/// counts as failed.
constexpr milliseconds kRecenterTimeout{10};

// The HDMI state machine's clock runs 1 % above the TMDS rate, the BVB
// clock at the rate of the first of these steps the TMDS rate is above.
/// The state machine's clock, in percent of the TMDS rate: `101`.
constexpr std::uint64_t kHsmPercent = 101;
constexpr std::uint64_t kPercent = 100;     ///< A whole, in percent: `100`.
/** @brief One step of the BVB clock. */
struct BvbStep {
  std::uint64_t above_hz;      ///< TMDS rates above this, in Hz...
  std::uint32_t rate_hz;       ///< ...take the BVB clock at this rate, in Hz.
};
/// The BVB clock's steps, the fastest first: above 297 MHz `300000000` Hz,
/// above 148.5 MHz `150000000`, else `75000000`. 1080p at 60 Hz, 148.5 MHz,
/// takes 75 MHz.
constexpr std::array<BvbStep, 3> kBvbSteps = {{
    {.above_hz = 297000000, .rate_hz = 300000000},
    {.above_hz = 148500000, .rate_hz = 150000000},
    {.above_hz = 0, .rate_hz = 75000000},
}};

// Colour conversion: each of three rows has four 16-bit coefficients
// (2.13 fixed point, the offset 9.6), two to a word, low first.
/// 219/255 in 2.13 fixed point: `0x1B7C`, full range to limited, on the
/// diagonal for an HDMI sink.
constexpr std::uint32_t kCscOneLimited = 0x1B7C;
/// 1 in 2.13 fixed point: `0x2000`, on the diagonal for a DVI sink.
constexpr std::uint32_t kCscOneFull = 0x2000;
/// 16, limited range's black, in 9.6 fixed point: `0x400`, each row's offset
/// for an HDMI sink; `0` for DVI.
constexpr std::uint32_t kCscOffsetLimited = 0x400;
constexpr unsigned kCscRows = 3;                   ///< One row for each colour: `3`.
constexpr unsigned kCscCoefficients = 4;           ///< Coefficients in a row: `4`.
constexpr unsigned kCscOffsetColumn = 3;           ///< The row's offset: column `3`, the last.
constexpr unsigned kCscCoefficientsPerWord = 2;    ///< Coefficients in a register: `2`, low first.
constexpr unsigned kCscCoefficientBits = 16;       ///< One coefficient's bits: `16`.

/// The AVI InfoFrame's slot, from its type. `StartHdmiOrDvi()` leaves it out
/// of the packets sent again, as it writes the AVI InfoFrame anew.
constexpr unsigned kAviSlot = PacketSlot(kAviInfoFrameType);

}  // namespace

bool DisplayPlugged(const HdmiPort &port) {
  return (Read(port.core + port.layout.hotplug) & hdmi::HotplugConnected) != 0;
}

bool StopInfoFrame(const HdmiPort &port, std::uint8_t type) {
  const unsigned slot = PacketSlot(type);
  ClearBits(port.core + port.layout.ram_packet_config, Bit(slot));
  return WaitForClear(port.core + port.layout.ram_packet_status, Bit(slot), kPacketTimeout);
}

bool WriteInfoFrame(const HdmiPort &port, std::span<const std::uint8_t> frame) {
  if (frame.empty()) {
    return false;
  }
  const std::uint8_t type = frame.front();
  if (!StopInfoFrame(port, type)) {
    return false;
  }
  const unsigned slot = PacketSlot(type);
  Mmio word = port.ram + hdmi::PacketStride * slot;
  for (const std::uint32_t value : PacketRamWords(frame)) {
    Write(word, value);
    word = word + kWordBytes;
  }
  SetBits(port.core + port.layout.ram_packet_config, Bit(slot));
  return WaitForSet(port.core + port.layout.ram_packet_status, Bit(slot), kPacketTimeout);
}

void RaiseHdmiClocks(std::uint64_t tmds_hz) {
  const auto hsm = static_cast<std::uint32_t>(
      std::max<std::uint64_t>(tmds_hz / kPercent * kHsmPercent, hdmi::HsmMinHz));
  std::uint32_t bvb = kBvbSteps.back().rate_hz;
  for (const BvbStep &step : kBvbSteps) {
    if (tmds_hz > step.above_hz) {
      bvb = step.rate_hz;
      break;
    }
  }
  if (ClockRate(hdmi::ClockHsm) < hsm) {
    SetClockRate({.clock_id = hdmi::ClockHsm, .hz = hsm});
  }
  if (ClockRate(hdmi::ClockBvb) < bvb) {
    SetClockRate({.clock_id = hdmi::ClockBvb, .hz = bvb});
  }
}

void WriteHdmiTimings(const HdmiPort &port, const Timing &timing) {
  const HdmiLayout &layout = port.layout;
  Write(port.core + layout.horza, (timing.v_positive ? hdmi::HorzAVsyncPositive : 0) |
                                      (timing.h_positive ? hdmi::HorzAHsyncPositive : 0) |
                                      Put(hdmi::HorzAFront, timing.h_front) |
                                      Put(hdmi::HorzAActive, timing.h_active));
  Write(port.core + layout.horzb, Put(hdmi::HorzBBack, timing.h_back) | Put(hdmi::HorzBSync, timing.h_sync));
  const std::uint32_t verta = Put(hdmi::VertASync, timing.v_sync) | Put(hdmi::VertAFront, timing.v_front) |
                              Put(hdmi::VertAActive, timing.v_active);
  Write(port.core + layout.verta0, verta);
  Write(port.core + layout.verta1, verta);
  // The second vertical set is the odd field's, offset by half a line.
  const unsigned half_line = timing.HTotal() / 2;
  Write(port.core + layout.vertb0, Put(hdmi::VertBOffset, 0) | Put(hdmi::VertBBack, timing.v_back));
  Write(port.core + layout.vertb1, Put(hdmi::VertBOffset, half_line) | Put(hdmi::VertBBack, timing.v_back));

  const Mmio deep_color = port.core + layout.deep_color_config1;
  PutField(deep_color, hdmi::DeepColorPackPhase, hdmi::DeepColorPackPhaseDefault);
  PutField(deep_color, hdmi::DeepColorDepth, hdmi::DeepColor8Bit);
  PutField(port.core + layout.gcp_word1, hdmi::GcpDepth, 0);
  PutField(port.core + layout.gcp_word1, hdmi::GcpByte0, hdmi::GcpClearAvMute);
  SetBits(port.core + layout.gcp_config, hdmi::GcpEnable);
  PutField(port.core + layout.misc_control, hdmi::MiscPixelRepeat, 0);  // no pixel repetition
  Write(port.dvp + hdmi::ClockStop, 0);
}

void WriteCscRows(const HdmiPort &port, bool limited) {
  const std::uint32_t one = limited ? kCscOneLimited : kCscOneFull;
  const std::uint32_t offset = limited ? kCscOffsetLimited : 0;
  for (unsigned row = 0; row < kCscRows; row++) {
    std::array<std::uint32_t, kCscCoefficients> coefficients{};
    coefficients.at(row) = one;
    coefficients.at(kCscOffsetColumn) = offset;
    const Mmio first = port.csc + (hdmi::Csc12_11 + hdmi::CscRowBytes * row);
    for (unsigned word = 0; word < kCscCoefficients / kCscCoefficientsPerWord; word++) {
      const unsigned low = kCscCoefficientsPerWord * word;
      Write(first + kWordBytes * word,
            coefficients.at(low + 1) << kCscCoefficientBits | coefficients.at(low));
    }
  }
}

void EnableCsc(const HdmiPort &port) {
  Write(port.csc + hdmi::CscChannelCtl, 0);
  Write(port.csc + hdmi::CscCtl, hdmi::CscEnable | Put(hdmi::CscMode, hdmi::CscModeCustom));
}

void FeedRgb(const HdmiPort &port) {
  Write(port.dvp + port.layout.vec_interface_cfg, 0);
  Write(port.dvp + port.layout.vec_interface_xbar, hdmi::XbarRgb);
}

void StartVideo(const HdmiPort &port, const Timing &timing) {
  const std::uint32_t vid = Read(port.vid_ctl) & ~(hdmi::VidVsyncLow | hdmi::VidHsyncLow);
  Write(port.vid_ctl, vid | hdmi::VidEnable | hdmi::VidClearRgb | hdmi::VidUnderflowEnable |
                          hdmi::VidFrameCounterReset | hdmi::VidBlankInsert |
                          (timing.v_positive ? 0 : hdmi::VidVsyncLow) |
                          (timing.h_positive ? 0 : hdmi::VidHsyncLow));
  ClearBits(port.vid_ctl, hdmi::VidBlankPixels);
}

bool StartHdmiOrDvi(const HdmiPort &port, bool hdmi_sink, std::uint32_t saved_packets,
                    const Timing &timing) {
  const Mmio scheduler = port.core + port.layout.scheduler_control;
  const Mmio packets = port.core + port.layout.ram_packet_config;
  if (!hdmi_sink) {
    ClearBits(packets, hdmi::RamPacketEnable);
    ClearBits(scheduler, hdmi::SchedHdmiMode);
    return WaitForClear(scheduler, hdmi::SchedHdmiActive, kHdmiModeTimeout);
  }
  SetBits(scheduler, hdmi::SchedHdmiMode);
  const bool active = WaitForSet(scheduler, hdmi::SchedHdmiActive, kHdmiModeTimeout);
  // Packet RAM on, with the packets that were being sent (the audio
  // InfoFrame) still on; then the AVI InfoFrame.
  Write(packets, hdmi::RamPacketEnable | (saved_packets & Mask(hdmi::RamPacketSlots) & ~Bit(kAviSlot)));
  return WriteInfoFrame(port, AviInfoFrame(timing)) && active;
}

bool RecenterFifo(const HdmiPort &port) {
  const Mmio fifo = port.core + port.layout.fifo_ctl;
  const std::uint32_t drift = Read(fifo) & hdmi::FifoWritable;
  // Twice, with a pause after the first.
  Write(fifo, drift & ~hdmi::FifoRecenter);
  Write(fifo, drift | hdmi::FifoRecenter);
  Delay(kRecenterSettle);
  Write(fifo, drift & ~hdmi::FifoRecenter);
  Write(fifo, drift | hdmi::FifoRecenter);
  return WaitForSet(fifo, hdmi::FifoRecenterDone, kRecenterTimeout);
}

std::optional<CtsChange> UpdateAudioClock(const HdmiPort &port, const Timing &timing,
                                          unsigned sample_rate) {
  const std::uint32_t crp = Read(port.core + port.layout.crp_cfg);
  if (sample_rate == 0 || (crp & hdmi::CrpExternalCts) == 0) {
    return std::nullopt;
  }
  const std::uint32_t cts =
      AudioCts({.tmds_hz = timing.pixel_hz, .acr_n = Get(hdmi::CrpN, crp), .sample_rate = sample_rate});
  const std::uint32_t was = Read(port.core + port.layout.cts0);
  Write(port.core + port.layout.cts0, cts);
  Write(port.core + port.layout.cts1, cts);
  return CtsChange{.cts = cts, .was = was};
}

}  // namespace kms
