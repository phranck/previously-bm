/**
 * @file hdmi_sound_device.cpp
 * @brief HDMI sound on either port: see `hdmi_sound_device.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/sound/hdmi_sound_device.hpp"

#include "core/hdmi/audio_clock.hpp"
#include "boards/raspberry-pi/display/hdmi_fields.hpp"
#include "core/hdmi/infoframe.hpp"
#include "boards/raspberry-pi/display/mmio.hpp"
#include "boards/raspberry-pi/display/board/regs.hpp"
#include "core/numbers/fraction.hpp"
#include "boards/raspberry-pi/log/log.hpp"

#include <algorithm>
#include <circle/machineinfo.h>
#include <iterator>

namespace {

/// The name the HDMI sound's lines carry in the log: `"sndhdmi"`, before a
/// display that takes no sound and the audio InfoFrame that can't be set or
/// stopped.
constexpr const char *kLogSource = "sndhdmi";

/// HDMI's audio clock on the Pi 4 and 5, as Circle takes it: `108000000` Hz,
/// 108 MHz. The MAI's sample rate ratio is it over the sample rate, `2250`
/// for 48 kHz.
constexpr unsigned long kAudioClockHz = 108000000;
/// The largest N of the MAI's sample rate ratio N/M: `16777215`, the 24 bits
/// of `MaiSampleRateN`.
constexpr unsigned long kMaiNMax = kms::FieldMax(kms::hdmi::MaiSampleRateN);
/// The largest M: `256`; `MAI_SMP` holds it less one in its 8 bits.
constexpr unsigned long kMaiMMax = kms::FieldMax(kms::hdmi::MaiSampleRateM) + 1;

/// The sample rates the MAI's format names, from code `1` on: `8000` Hz is
/// `1`, `48000` is `9`, `192000` is `15`. `SampleRateCode()` looks the rate up
/// here.
constexpr std::array<unsigned, 15> kMaiSampleRates = {8000,  11025, 12000, 16000,  22050,  24000,  32000, 44100,
                                                       48000, 64000, 88200, 96000, 128000, 176400, 192000};
/// The DMA buffers played in turn: `2`, so one is filled while the other
/// plays.
constexpr unsigned kDmaBuffers = 2;
/// HDMI1's number: `1`. Its audio clock may be gated, and `Start()` ungates
/// it; any port but `0` is taken as it.
constexpr unsigned kHdmi1 = 1;

/**
 * @brief The MAI format's code for a sample rate.
 * @param rate The sample rate, any.
 * @return Its code, `1` to `15` (`kMaiSampleRates`); `0` for one the format
 *         doesn't name.
 */
std::uint32_t SampleRateCode(unsigned rate) {
  const auto *found = std::ranges::find(kMaiSampleRates, rate);
  if (found == kMaiSampleRates.end()) {
    return 0;
  }
  return static_cast<std::uint32_t>(std::distance(kMaiSampleRates.begin(), found)) + 1;
}

/**
 * @brief Whether the SoC is the BCM2712's D0 stepping.
 * @return `true` on a Pi 5 with the D0 stepping: other DMA requests, `12`
 *         and `13` rather than `10` and `17`, and the MAI threshold's fields
 *         moved; `false` on the Pi 4 and an earlier Pi 5.
 */
bool SteppingD0() {
#if RASPPI >= 5
  return CMachineInfo::Get()->GetSoCStepping() >= SoCSteppingD0;
#else
  return false;
#endif
}

/**
 * @brief `MAI_THR` as Circle sets it.
 * @return The thresholds for the SoC: on the D0 stepping its panic
 *         thresholds `0x10` and its DREQ thresholds `0x1C` at their moved
 *         fields, else `16` in each of the four.
 */
std::uint32_t MaiThresholds() {
  using namespace kms::hdmi;
  if (SteppingD0()) {
    return MaiThresholdPanicD0 << MaiThresholdPanicHighShiftD0 | MaiThresholdPanicD0 << MaiThresholdPanicLowShiftD0 |
           MaiThresholdDreqD0 << MaiThresholdDreqHighShiftD0 | MaiThresholdDreqD0 << MaiThresholdDreqLowShiftD0;
  }
  return MaiThresholdDefault << MaiThresholdPanicHighShift | MaiThresholdDefault << MaiThresholdPanicLowShift |
         MaiThresholdDefault << MaiThresholdDreqHighShift | MaiThresholdDefault << MaiThresholdDreqLowShift;
}

/**
 * @brief The port's wiring.
 * @param port `0` for HDMI0, `1` for HDMI1; no other.
 * @return Its registers, from the board's port table (`kms::Ports`).
 */
const kms::PortWiring &Wiring(unsigned port) { return kms::Ports.at(port).wiring; }

}  // namespace

Pi4HdmiSound::Pi4HdmiSound(CInterruptSystem *interrupt, unsigned port, const HdmiSoundFormat &format)
    : CSoundBaseDevice(SoundFormatIEC958, 0, format.sample_rate),
      m_nPort(port == 0 ? 0 : kHdmi1),
      m_Wiring(Wiring(m_nPort)),
      m_Format(format),
      m_DmaChannel(std::make_unique<CDMAChannel>(DMA_CHANNEL_LITE, interrupt)) {
  for (prvsly::HeapArray<std::uint32_t> &buffer : m_DmaBuffers) {
    buffer.Allocate(m_Format.chunk_size);
  }
}

Pi4HdmiSound::~Pi4HdmiSound() { ResetHdmi(); }

bool Pi4HdmiSound::DisplayOn(unsigned port) { return kms::DisplayPlugged(Wiring(port).hdmi); }

std::optional<unsigned> Pi4HdmiSound::ConnectedPort() {
  for (unsigned port = 0; port < kms::Ports.size(); port++) {
    if (DisplayOn(port)) {
      return port;
    }
  }
  return std::nullopt;
}

boolean Pi4HdmiSound::Start() {
  if (m_State.load() != State::Created && m_State.load() != State::Idle) {
    return FALSE;
  }
  if (std::ranges::any_of(m_DmaBuffers, [](const prvsly::HeapArray<std::uint32_t> &buffer) { return buffer.Empty(); })) {
    m_State = State::Error;
    return FALSE;
  }
  const kms::HdmiPort &hdmi = m_Wiring.hdmi;
  if (m_State.load() == State::Created) {
    if ((kms::Read(hdmi.core + hdmi.layout.ram_packet_config) & kms::hdmi::RamPacketEnable) == 0) {
      prvsly::LogLine(kLogSource, LogWarning) << "HDMI" << m_nPort << ": the display takes no sound";
      m_State = State::Error;
      return FALSE;
    }
    if (m_nPort == kHdmi1) {
      kms::ClearBits(kms::FromBus(kms::hdmi::DvpBus) + kms::hdmi::DvpMiscConfig, kms::hdmi::DvpHdmi1AudioClockOff);
    }
    // As Circle on the Pi 4: the pixel clock for CTS is the BVB clock.
    m_ulPixelClockRate = CMachineInfo::Get()->GetClockRate(CLOCK_ID_PIXEL_BVB);
    if (m_ulPixelClockRate == 0) {
      m_State = State::Error;
      return FALSE;
    }
    RunHdmi();
    m_State = State::Idle;
  }
  m_State = State::Running;

  for (prvsly::HeapArray<std::uint32_t> &buffer : m_DmaBuffers) {
    buffer.Fill(0);
  }
  const std::size_t bytes = std::size_t{m_Format.chunk_size} * sizeof(std::uint32_t);
  std::array<const void *, kDmaBuffers> buffers = {m_DmaBuffers.front().Span().data(),
                                                   m_DmaBuffers.back().Span().data()};
  const unsigned dreq = SteppingD0() ? m_Wiring.audio_dreq_d0 : m_Wiring.audio_dreq;
  m_DmaChannel->SetupCyclicIOWrite(static_cast<uintptr>(m_Wiring.mai + kms::hdmi::MaiData), buffers.data(),
                                   kDmaBuffers, bytes, static_cast<TDREQ>(dreq));
  m_DmaChannel->SetCompletionRoutine(DmaCompletionStub, this);
  m_DmaChannel->Start();

  PowerPhy(true);
  kms::Write(m_Wiring.mai + kms::hdmi::MaiControl, std::uint32_t{IEC958_HW_CHANNELS} << kms::hdmi::MaiChannelNumberShift |
                                                       kms::hdmi::MaiWholeSample | kms::hdmi::MaiChannelAlign |
                                                       kms::hdmi::MaiEnable);
  return TRUE;
}

void Pi4HdmiSound::Cancel() {
  m_SpinLock.Acquire();
  if (m_State.load() == State::Running) {
    m_State = State::Cancelled;
    m_SpinLock.Release();
    m_DmaChannel->Cancel();
    StopHdmi();
    m_SpinLock.Acquire();
    m_State = State::Idle;
  }
  m_SpinLock.Release();
}

boolean Pi4HdmiSound::IsActive() const {
  const State state = m_State.load();
  return state == State::Running || state == State::Cancelled ? TRUE : FALSE;
}

void Pi4HdmiSound::RunHdmi() {
  using namespace kms::hdmi;
  const kms::HdmiPort &hdmi = m_Wiring.hdmi;
  // The MAI's sample rate: the audio clock over the sample rate as N/M.
  const prvsly::Fraction ratio = prvsly::BestFraction({.value = kAudioClockHz, .divisor = m_Format.sample_rate},
                                                      {.numerator = kMaiNMax, .denominator = kMaiMMax});
  const std::uint32_t acr_n = kms::AudioN(m_Format.sample_rate);
  const std::uint32_t cts =
      kms::AudioCts({.tmds_hz = m_ulPixelClockRate, .acr_n = acr_n, .sample_rate = m_Format.sample_rate});

  kms::Write(m_Wiring.mai + MaiControl, MaiReset | MaiFlush | MaiDelayed | MaiErrorEmpty | MaiErrorFull);
  kms::Write(m_Wiring.mai + MaiSampleRate, kms::Put(MaiSampleRateN, static_cast<std::uint32_t>(ratio.numerator)) |
                                               kms::Put(MaiSampleRateM, static_cast<std::uint32_t>(ratio.denominator - 1)));
  kms::Write(m_Wiring.mai + MaiFormat, SampleRateCode(m_Format.sample_rate) << MaiFormatSampleRateShift |
                                           MaiFormatPcm << MaiFormatAudioFormatShift);
  kms::Write(m_Wiring.mai + MaiThreshold, MaiThresholds());
  kms::Write(hdmi.core + hdmi.layout.mai_config, MaiConfigBitReverse | MaiConfigFormatReverse | MaiConfigTwoChannels);
  kms::Write(hdmi.core + hdmi.layout.mai_channel_map, MaiChannelMapStereo);
  kms::Write(hdmi.core + hdmi.layout.audio_packet_config,
             AudioPacketZeroOnSampleFlat | AudioPacketZeroInactive |
                 std::uint32_t{IEC958_B_FRAME_PREAMBLE} << AudioPacketBFrameShift | AudioPacketCeaTwoChannels);
  kms::Write(hdmi.core + hdmi.layout.crp_cfg, CrpExternalCts | kms::Put(CrpN, acr_n));
  kms::Write(hdmi.core + hdmi.layout.cts0, cts);
  kms::Write(hdmi.core + hdmi.layout.cts1, cts);

  if (!kms::WriteInfoFrame(hdmi, kms::AudioInfoFrame())) {
    prvsly::LogLine(kLogSource, LogError) << "Cannot set the audio InfoFrame";
  }
}

void Pi4HdmiSound::PowerPhy(bool on) {
  if (!kms::hdmi::SoundPhyPowerdown) {
    return;
  }
  const kms::Mmio reg = m_Wiring.phy + kms::hdmi::SoundPhyPowerdown->offset;
  if (on) {
    kms::ClearBits(reg, kms::hdmi::SoundPhyPowerdown->bit);
  } else {
    kms::SetBits(reg, kms::hdmi::SoundPhyPowerdown->bit);
  }
}

void Pi4HdmiSound::StopHdmi() {
  using namespace kms::hdmi;
  kms::Write(m_Wiring.mai + MaiControl, MaiDelayed | MaiErrorEmpty | MaiErrorFull);
  PowerPhy(false);
}

void Pi4HdmiSound::ResetHdmi() {
  using namespace kms::hdmi;
  if (!kms::StopInfoFrame(m_Wiring.hdmi, kms::kAudioInfoFrameType)) {
    prvsly::LogLine(kLogSource, LogWarning) << "Cannot stop the audio InfoFrame";
  }
  kms::Write(m_Wiring.mai + MaiControl, MaiReset);
  kms::Write(m_Wiring.mai + MaiControl, MaiErrorFull);
  kms::Write(m_Wiring.mai + MaiControl, MaiFlush);
}

void Pi4HdmiSound::DmaCompletion(const DmaDone &done) {
  m_SpinLock.Acquire();
  if (m_State.load() != State::Running) {
    m_SpinLock.Release();
    return;
  }
  if (!done.ok) {
    m_State = State::Error;
    m_SpinLock.Release();
    m_DmaChannel->Cancel();
    StopHdmi();
    return;
  }
  const std::span<std::uint32_t> chunk = m_DmaBuffers.at(done.buffer).Span();
  // Circle's GetChunk() always fills the whole chunk, with silence where the
  // queue runs dry, so its count says nothing here.
  static_cast<void>(GetChunk(chunk.data(), m_Format.chunk_size));
  m_SpinLock.Release();
}

// Circle's TDMACompletionRoutine has this signature.
void Pi4HdmiSound::DmaCompletionStub(unsigned channel, unsigned buffer,  // NOLINT(bugprone-easily-swappable-parameters): see above
                                     boolean ok, void *param) {
  static_cast<void>(channel);
  static_cast<Pi4HdmiSound *>(param)->DmaCompletion({.buffer = buffer, .ok = ok != FALSE});
}
