/**
 * @file mode_setter.cpp
 * @brief Re-timing an HDMI port: see `mode_setter.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/display/mode_setter.hpp"

#include "boards/raspberry-pi/display/clock.hpp"
#include "boards/raspberry-pi/display/hdmi_fields.hpp"
#include "boards/raspberry-pi/display/log_source.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"
#include "boards/raspberry-pi/display/pixel_valve.hpp"
#include "boards/raspberry-pi/display/pv_fields.hpp"
#include "boards/raspberry-pi/log/log.hpp"

namespace kms {

namespace {

using std::chrono::milliseconds;

/// The longest the pixel valve takes to stop video: 1 ms, holding the core.
/// `Disable()` goes on after it whether or not video stopped.
constexpr milliseconds kVideoStopTimeout{1};
/// The wait after video stops: 20 ms, holding the core; otherwise a pixel
/// can stick in a FIFO between the pixel valve and HDMI.
constexpr milliseconds kFifoDrain{20};
/// The wait after blanking, before the board's later bits are cleared: 1 ms.
constexpr milliseconds kBlankSettle{1};

/// HDMI0's port number: `0`; only its EDID is also asked for with the older
/// tag.
constexpr unsigned kHdmi0 = 0;
/// HDMI1's: `1`, which `SetPort()` takes any other number for.
constexpr unsigned kHdmi1 = 1;

/// What the EDID log line names after the port for the firmware's EDID:
/// nothing, `"EDID (HDMI0): "`.
constexpr const char *kFromFirmware = "";
/// What it names for one read over DDC: `", DDC"`, `"EDID (HDMI0, DDC): "`.
constexpr const char *kFromDdc = ", DDC";

/**
 * @brief What kind of sink an EDID describes, for the log.
 * @param edid The EDID.
 * @return `"HDMI"`, `"DVI"` or `"not valid"`.
 */
const char *SinkName(const Edid &edid) {
  if (!edid.valid) {
    return "not valid";
  }
  return edid.hdmi ? "HDMI" : "DVI";
}

/**
 * @brief Logs what an EDID holds, each detailed timing on a line of its own.
 *
 * The log hears `"EDID (HDMI"`, the port, @p origin, `"): "`, the blocks,
 * `"HDMI"`, `"DVI"` or `"not valid"`, the video modes and the detailed
 * timings, then `"EDID timing "` for each, the first marked `", preferred"`
 * if it is.
 *
 * @param port `0` for HDMI0, `1` for HDMI1.
 * @param origin Where it was read: `kFromFirmware` or `kFromDdc`.
 * @param read The EDID.
 */
void LogEdid(unsigned port, const char *origin, const DisplayEdid &read) {
  prvsly::LogLine(kLogSource, LogNotice) << "EDID (HDMI" << port << origin << "): " << read.blocks
                                         << " block(s), " << SinkName(read.edid) << ", "
                                         << read.edid.vic_count << " video modes, "
                                         << read.edid.detailed_count << " detailed timing(s)";
  bool first = true;
  for (const Timing &timing : read.edid.DetailedModes()) {
    prvsly::LogLine(kLogSource, LogNotice) << "EDID timing " << ModeText(timing).View()
                                           << (first && read.edid.first_is_preferred ? ", preferred" : "");
    first = false;
  }
}

}  // namespace

void LogNoListedMode(const Size &size, double fps, const prvsly::TextLine &kept) {
  prvsly::LogLine(kLogSource, LogNotice) << "No " << size.width << 'x' << size.height << " mode at "
                                         << prvsly::Fixed{.value = fps, .decimals = kFpsLogDecimals}
                                         << " Hz the display lists; keeping " << kept.View();
}

void LogNoPreferredMode(const prvsly::TextLine &kept) {
  prvsly::LogLine(kLogSource, LogNotice) << "The display names no preferred mode; keeping " << kept.View();
}

void LogCannotRun(const Timing &mode, const prvsly::TextLine &kept) {
  prvsly::LogLine(kLogSource, LogNotice) << "This HDMI port can't run " << ModeText(mode).View() << "; keeping "
                                         << kept.View();
}

bool HdmiModeSetter::CanRun(const Timing &timing) const {
  return PhyCanRun(timing.pixel_hz) && FitsPixelsPerClock(timing, PixelsPerClock());
}

void HdmiModeSetter::SetPort(unsigned port) {
  m_nPort = port == kHdmi0 ? kHdmi0 : kHdmi1;
  m_Wiring = BoardPort(m_nPort);
}

void HdmiModeSetter::NoteFirmwarePixelValve(unsigned pixels_per_clock) {
  prvsly::LogLine(kLogSource, LogNotice) << "Pixel valve at " << pixels_per_clock << " pixel(s) a clock";
}

std::uint32_t HdmiModeSetter::VControlExtra() const { return 0; }

void HdmiModeSetter::WritePixelValveExtras() {}

std::optional<Timing> HdmiModeSetter::Current() {
  // The pixel valve's timings, read back.
  const Mmio pv = m_Wiring.pv;
  if (!PixelValveRunning(pv)) {
    return std::nullopt;
  }
  // A mode set here may be the display's own, which isn't among the known
  // modes the read back is matched against.
  if (m_Set) {
    return m_Set;
  }
  const std::uint32_t horza = Read(pv + pv::HorzA);
  const std::uint32_t horzb = Read(pv + pv::HorzB);
  const std::uint32_t verta = Read(pv + pv::VertA);
  const std::uint32_t vertb = Read(pv + pv::VertB);
  const unsigned v_active = Get(pv::SyncOrActive, vertb);
  const unsigned v_total =
      Get(pv::Porch, vertb) + v_active + Get(pv::SyncOrActive, verta) + Get(pv::Porch, verta);
  const unsigned h_columns = Get(pv::Porch, horzb) + Get(pv::SyncOrActive, horzb) +
                             Get(pv::SyncOrActive, horza) + Get(pv::Porch, horza);
  ModeTotals totals{};
  const Timing *known = nullptr;
  unsigned found_at = 0;
  for (const unsigned ppc : PixelsPerClockTried()) {
    totals = {.h_active = Get(pv::SyncOrActive, horzb) * ppc,
              .h_total = h_columns * ppc,
              .v_active = v_active,
              .v_total = v_total};
    known = FindMode(totals);
    if (known != nullptr) {
      found_at = ppc;
      break;
    }
  }
  if (!m_bPvRead) {
    m_bPvRead = true;
    if (known != nullptr) {
      NoteFirmwarePixelValve(found_at);
    }
  }
  if (known == nullptr) {
    prvsly::LogLine(kLogSource, LogNotice)
        << "Video mode " << totals.h_active << 'x' << totals.v_active << " (totals " << totals.h_total
        << 'x' << totals.v_total << ") isn't one the kernel knows";
    return std::nullopt;
  }
  return *known;
}

const Edid &HdmiModeSetter::GetEdid() {
  if (m_Edid) {
    return m_Edid->edid;
  }
  // The display on the port now, which may have come after the firmware read
  // its EDID.
  const std::optional<DisplayEdid> over_ddc = ReadEdidOverDdc();
  if (over_ddc) {
    LogEdid(m_nPort, kFromDdc, *over_ddc);
    if (over_ddc->edid.valid) {
      m_Edid = over_ddc;
      return m_Edid->edid;
    }
  }
  // For HDMI0, the older tag too if the newer one gives nothing usable.
  m_Edid = ReadDisplayEdid({.display_id = m_Wiring.display_id, .default_display_too = m_nPort == kHdmi0});
  LogEdid(m_nPort, kFromFirmware, *m_Edid);
  return m_Edid->edid;
}

std::optional<DisplayEdid> HdmiModeSetter::ReadEdidOverDdc() { return std::nullopt; }

bool HdmiModeSetter::Set(ScanoutChannel &channel, const Timing &timing, unsigned audio_sample_rate,
                         const std::function<void()> &reinstall) {
  const std::optional<Timing> old = Current();
  if (!old || !CanRun(timing)) {
    return false;
  }
  if (Apply(channel, timing, audio_sample_rate, reinstall)) {
    m_Set = timing;
    prvsly::LogLine(kLogSource, LogNotice) << "Video mode " << ModeText(timing).View();
    return true;
  }
  prvsly::LogLine(kLogSource, LogError) << "Setting the video mode failed; going back";
  if (Apply(channel, *old, audio_sample_rate, reinstall)) {
    m_Set = old;
  }
  return false;
}

bool HdmiModeSetter::Start(ScanoutChannel &channel, const Timing &timing, unsigned audio_sample_rate,
                           const std::function<void()> &reinstall) {
  if (!CanRun(timing)) {
    return false;
  }
  if (!Apply(channel, timing, audio_sample_rate, reinstall)) {
    prvsly::LogLine(kLogSource, LogError) << "Starting the video mode failed";
    return false;
  }
  m_Set = timing;
  prvsly::LogLine(kLogSource, LogNotice) << "Video mode " << ModeText(timing).View();
  return true;
}

void HdmiModeSetter::Disable(ScanoutChannel &channel) {
  const HdmiPort &hdmi = m_Wiring.hdmi;
  const Mmio pv = m_Wiring.pv;
  const Mmio packets = hdmi.core + hdmi.layout.ram_packet_config;
  m_nSavedPackets = Read(packets);

  ClearBits(pv + pv::VControl, pv::VideoEnable);
  WaitForClear(pv + pv::VControl, pv::VideoEnable, kVideoStopTimeout);
  Delay(kFifoDrain);

  const VideoStop stop = StopVideoBits();
  Write(packets, 0);
  SetBits(hdmi.vid_ctl, stop.set);
  Delay(kBlankSettle);
  if (stop.clear_after != 0) {
    ClearBits(hdmi.vid_ctl, stop.clear_after);
  }

  ClearBits(pv + pv::Control, pv::Enable);
  SetBits(pv + pv::Control, pv::FifoClear);

  channel.StopChannel();

  SetBits(hdmi.vid_ctl, hdmi::VidBlankPixels);
  PowerDownPhy();
}

void HdmiModeSetter::SetPixelValve(const Timing &timing) {
  const Mmio pv = m_Wiring.pv;
  const unsigned ppc = PixelsPerClock();
  Write(pv + pv::HorzA, Put(pv::Porch, timing.h_back / ppc) | Put(pv::SyncOrActive, timing.h_sync / ppc));
  Write(pv + pv::HorzB, Put(pv::Porch, timing.h_front / ppc) | Put(pv::SyncOrActive, timing.h_active / ppc));
  Write(pv + pv::VertA, Put(pv::Porch, timing.v_back) | Put(pv::SyncOrActive, timing.v_sync));
  Write(pv + pv::VertB, Put(pv::Porch, timing.v_front) | Put(pv::SyncOrActive, timing.v_active));
  Write(pv + pv::VControl, pv::Continuous | VControlExtra());
  Write(pv + pv::VsyncdEven, 0);
  Write(pv + pv::MuxCfg, Put(pv::Mux, pv::MuxNoSwap));
  WritePixelValveExtras();

  const unsigned level = FifoLevel();
  Write(pv + pv::Control, pv::FifoClear | Put(pv::FifoLevelHigh, level >> pv::FifoLevelLowBits) |
                              Put(pv::FifoLevelLow, level) | Put(pv::Format, pv::Format24Bit) |
                              pv::ClearAtStart | pv::TriggerUnderflow | pv::WaitHstart |
                              Put(pv::ClockSelect, pv::ClockHdmi));
  SetBits(pv + pv::Control, pv::Enable);
}

bool HdmiModeSetter::Apply(ScanoutChannel &channel, const Timing &timing, unsigned audio_sample_rate,
                           const std::function<void()> &reinstall) {
  const HdmiPort &hdmi = m_Wiring.hdmi;
  const bool hdmi_sink = GetEdid().hdmi;
  Disable(channel);

  // HVS channel: the picture's list, then the channel itself.
  if (reinstall) {
    reinstall();
  }
  channel.StartChannel({.width = timing.h_active, .height = timing.v_active});

  // HDMI before the PV.
  RaiseHdmiClocks(timing.pixel_hz);
  SetPhy(timing.pixel_hz);
  SetBits(hdmi.core + hdmi.layout.scheduler_control,
          hdmi::SchedManualFormat | hdmi::SchedIgnoreVsyncPredicts);
  WriteHdmiTimings(hdmi, timing);

  SetPixelValve(timing);

  // HDMI after the PV is enabled, before video.
  FeedRgb(hdmi);
  WriteCscRows(hdmi, hdmi_sink);
  EnableCsc(hdmi);
  Write(hdmi.core + hdmi.layout.fifo_ctl, hdmi::FifoMasterSlave);

  SetBits(m_Wiring.pv + pv::VControl, pv::VideoEnable);

  // HDMI after video enable: un-blanked.
  StartVideo(hdmi, timing);
  bool ok = StartHdmiOrDvi(hdmi, hdmi_sink, m_nSavedPackets, timing);
  ok = RecenterFifo(hdmi) && ok;

  // HDMI sound's clock regeneration for the new TMDS rate.
  SetAudioClock(timing, audio_sample_rate);
  return ok;
}

bool HdmiModeSetter::KeepSizeMatchRate(ScanoutChannel &channel, const Timing &current,
                                       const ModeRequest &request, const std::function<void()> &reinstall) {
  const std::optional<Timing> same = ChooseMode(current, request.fps, GetEdid());
  if (!same) {
    LogNoListedMode({.width = current.h_active, .height = current.v_active}, request.fps,
                    prvsly::TextLine{} << prvsly::Fixed{.value = current.Refresh(), .decimals = kFpsLogDecimals}
                                       << " Hz");
    SetAudioClock(current, request.audio_sample_rate);
    return false;
  }
  if (SameMode(*same, current)) {
    // The firmware's mode is the one wanted; the sound's clock for it.
    SetAudioClock(current, request.audio_sample_rate);
    return false;
  }
  Set(channel, *same, request.audio_sample_rate, reinstall);
  return true;
}

void HdmiModeSetter::SetAudioClock(const Timing &timing, unsigned audio_sample_rate) {
  const std::optional<CtsChange> change = UpdateAudioClock(m_Wiring.hdmi, timing, audio_sample_rate);
  if (change && change->cts != change->was) {
    prvsly::LogLine(kLogSource, LogNotice) << "HDMI sound: CTS " << change->cts << " (was " << change->was
                                           << ") for a " << timing.pixel_hz / kHzPerKhz << " kHz pixel clock";
  }
}

}  // namespace kms
