/**
 * @file sound_output.cpp
 * @brief The Pi 4's and 5's sound: see `sound_output.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/sound/sound_output.hpp"

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/device_lookup.hpp"
#include "boards/raspberry-pi/sound/hdmi_sound_device.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/idle/core_meters.hpp"
#include "core/memory/span_at.hpp"
#include "host/profiler.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <circle/machineinfo.h>
#include <circle/multicore.h>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace {

/// The name the sound's lines carry in the log: `"sound"`, before which
/// output plays, the queue that can't be allocated, an output that doesn't
/// start or stop, a USB sound device removed, and a missing USB sound device
/// or headphone jack.
constexpr const char *kLogSource = "sound";

/// Full volume, in percent: `100`. `Initialize()` clamps the volume to `0`
/// to it.
constexpr int kVolumeMax = 100;
/// The gain at full volume: `256`, by which `WriteOut()` divides again, so
/// full volume leaves a sample as it is.
constexpr int kFullGain = 256;
/// Frames handled at a time: `512`, the room of the stereo buffers on the
/// stack of `Write()`, for mono, and of `WriteOut()`, `2048` bytes each.
constexpr unsigned kWriteFrames = 512;

/// The name prefix of the first USB audio device's streaming interfaces:
/// `"uaudio1-"`, which Circle numbers from `kUsbFirstStreaming`
/// (`lib/usb/usbaudiostreaming.cpp`, `DeviceNamePattern`).
constexpr const char *kUsbStreamingPrefix = "uaudio1-";
/// The number of the first streaming interface: `1`, as in `"uaudio1-1"`.
constexpr unsigned kUsbFirstStreaming = 1;
/// Circle's kernel option `soundopt=24`, with which its USB audio driver
/// sends 24-bit samples; with any other value 16-bit ones
/// (`lib/sound/usbsoundbasedevice.cpp` and `lib/usb/usbaudiostreaming.cpp`,
/// their constructors).
constexpr unsigned kUsbWideSoundOption = 24;
/// The bytes of a 24-bit sample on USB: `3`.
constexpr unsigned kUsbWideSampleBytes = 3;
/// The bytes of a 16-bit sample on USB: `2`.
constexpr unsigned kUsbSampleBytes = 2;
/// How long an output given up has to stop: `200` ms, the time Circle's USB
/// audio driver gives its own stream as its device is removed
/// (`lib/sound/usbsoundbasedevice.cpp`, `DeviceRemovedHandler()`). HDMI and
/// the headphone jack stop within one DMA transfer, 32 ms at most.
constexpr std::chrono::milliseconds kStopWait{200};
/// How long core 0 waits for core 1 to leave the output it gives up: `200`
/// ms. A use copies one block of samples and lasts microseconds, so a wait
/// that long means core 1 is stuck inside a use.
constexpr std::chrono::milliseconds kHandoffWait{200};

/**
 * @brief The outputs this board has that can be missing.
 * @param usb Whether a USB sound device's output is plugged in now.
 * @return @p usb; a headphone jack on the Pi 4 B, none on the Pi 400 and on
 *         the Pi 5, 500 and 500+ (`RASPPI` `5`); and a display where either
 *         HDMI port's hot plug line says one is plugged in
 *         (`Pi4HdmiSound::ConnectedPort()`).
 */
prvsly::SoundBoard ThisBoard(bool usb) {
  const bool display = Pi4HdmiSound::ConnectedPort().has_value();
#if RASPPI >= 5
  return {.usb = usb, .jack = false, .display = display};
#else
  return {.usb = usb, .jack = CMachineInfo::Get()->GetMachineModel() != MachineModel400, .display = display};
#endif
}

/**
 * @brief The USB sound device's output that Circle's USB audio driver,
 *        made for its first device, plays on.
 *
 * The first streaming interface of the first USB audio device that is an
 * output, as the driver's own `GetStreamingDevice()` chooses it
 * (`lib/sound/usbsoundbasedevice.cpp`), which is private to it. Looking
 * first leaves the driver unmade without a device, so the log hears no
 * warning from it then.
 *
 * @param names Circle's device names.
 * @return The output, or `nullptr` without a USB sound device plugged in.
 */
CUSBAudioStreamingDevice *FindUsbOutput(CDeviceNameService &names) {
  for (unsigned number = kUsbFirstStreaming;; ++number) {
    CUSBAudioStreamingDevice *stream = prvsly::FindDevice<CUSBAudioStreamingDevice>(names, kUsbStreamingPrefix, number);
    if (stream == nullptr || stream->GetDeviceInfo().IsOutput) {
      return stream;
    }
  }
}

/**
 * @brief The bytes of one of a USB output's frames, as Circle's driver sends
 *        them.
 * @param usb The output.
 * @return Its channels times the bytes of a sample: `3` with `soundopt=24`,
 *         else `2`.
 */
unsigned UsbFrameBytes(const CUSBAudioStreamingDevice &usb) {
  const unsigned sample_bytes =
      CKernelOptions::Get()->GetSoundOption() == kUsbWideSoundOption ? kUsbWideSampleBytes : kUsbSampleBytes;
  return usb.GetDeviceInfo().NumChannels * sample_bytes;
}

/**
 * @brief Stops an output that is given up, so its driver can be destroyed.
 *
 * A USB sound device that was removed has stopped already, in Circle's
 * removed handler. No destructor of Circle's sound drivers stops a running
 * transfer: the USB driver's asserts require an idle device, so an output
 * that does not stop within `kStopWait` is kept by the caller and destroyed
 * only once idle. The log hears a warning for it.
 *
 * @param device The driver; core 0.
 * @return `true` once the driver is idle; `false` if it is still running when
 *         `kStopWait` runs out.
 */
bool Stop(CSoundBaseDevice &device) {
  device.Cancel();
  const ClockTicks deadline = ClockNow() + std::chrono::duration_cast<ClockTicks>(kStopWait);
  while (device.IsActive()) {
    if (ClockNow() > deadline) {
      prvsly::LogLine(kLogSource, LogWarning) << "Sound output does not stop";
      return false;
    }
  }
  return true;
}

}  // namespace

std::unique_ptr<Pi4Sound::Playing> Pi4Sound::Start(std::unique_ptr<CSoundBaseDevice> device,
                                                   const prvsly::SoundState &state) {
  // Everything but Write(), the queue level and IsActive() has to happen on
  // core 0 (Circle's soundbasedevice.h), so the device is set up and started
  // here, before the emulator runs; the write job and core 1 use only those.
  // Until the emulator writes, the driver sends silence.
  if (!device->AllocateQueueFrames(prvsly::kPiSoundQueueFrames)) {
    prvsly::LogLine(kLogSource, LogError) << "Cannot allocate the sound queue";
    return nullptr;
  }
  device->SetWriteFormat(SoundFormatSigned16, kStereo);
  if (!device->Start()) {
    prvsly::LogLine(kLogSource, LogWarning) << "Cannot start " << state.name.View() << " sound";
    return nullptr;
  }
  std::unique_ptr<Playing> playing = std::make_unique<Playing>(*this);
  playing->device = std::move(device);
  playing->queue = kQueue;
  playing->state = state;
  prvsly::LogLine(kLogSource, LogNotice) << state.name.View() << " sound, " << kSampleRate << " Hz";
  return playing;
}

std::unique_ptr<Pi4Sound::Playing> Pi4Sound::StartUsb(CUSBAudioStreamingDevice &usb) {
  const char *product = usb.GetProperty(CDevice::PropertyProduct);
  std::unique_ptr<Playing> playing =
      Start(std::make_unique<CUSBSoundBaseDevice>(kSampleRate),
            prvsly::UsbSoundState(product == nullptr ? std::string_view{} : std::string_view{product}));
  if (playing != nullptr) {
    // The driver plays on the output FindUsbOutput() found, whose Setup()
    // inside Start() has computed the chunk it sends.
    playing->queue = prvsly::UsbSoundQueue(usb.GetChunkSizeBytes(), UsbFrameBytes(usb));
  }
  return playing;
}

std::unique_ptr<Pi4Sound::Playing> Pi4Sound::StartPort(prvsly::SoundPort port, CUSBAudioStreamingDevice *usb,
                                                       std::optional<unsigned> hdmi_port) {
  switch (port) {
  case prvsly::SoundPort::Usb: {
    if (usb == nullptr) {
      return nullptr;
    }
    std::unique_ptr<Playing> playing = StartUsb(*usb);
    TakeUsb(*usb);
    return playing;
  }
  case prvsly::SoundPort::Hdmi: {
    // The port asked for, else the one with a display on it (HDMI0 if both, or neither).
    const unsigned hdmi = hdmi_port ? *hdmi_port : Pi4HdmiSound::ConnectedPort().value_or(0);
    std::unique_ptr<Playing> playing =
        Start(std::make_unique<Pi4HdmiSound>(m_pInterrupt, hdmi,
                                             HdmiSoundFormat{.sample_rate = kSampleRate, .chunk_size = kTransferSamples}),
              prvsly::HdmiSoundState(hdmi));
    if (playing != nullptr) {
      playing->hdmi = hdmi;
    }
    return playing;
  }
  case prvsly::SoundPort::HeadphoneJack:
    return Start(std::make_unique<CPWMSoundBaseDevice>(m_pInterrupt, kSampleRate, kTransferSamples),
                 prvsly::HeadphoneJackSoundState());
  }
  return nullptr;
}

bool Pi4Sound::TryOutputs(const prvsly::SoundOrder &order, CUSBAudioStreamingDevice *usb,
                          std::optional<unsigned> hdmi) {
  if (order.usb_missing) {
    prvsly::LogLine(kLogSource, LogWarning) << "No USB sound device; no sound until one is plugged in";
  }
  if (order.jack_missing) {
    prvsly::LogLine(kLogSource, LogWarning) << "No headphone jack; sound goes to HDMI";
  }
  for (const prvsly::SoundPort port : order.Tried()) {
    std::unique_ptr<Playing> next = StartPort(port, usb, hdmi);
    if (next != nullptr) {
      Play(std::move(next));
      return true;
    }
  }
  return false;
}

void Pi4Sound::Play(std::unique_ptr<Playing> next) {
  // Core 1 finds the new output from its next call on. The old one is
  // stopped and destroyed only once core 1 has left every call that found
  // it and its write job is idle, so no other core writes to a driver that
  // is gone. Where core 1 does not leave it in time, the old one is kept: a
  // stuck call may still hold it.
  const prvsly::Handoff<Playing>::Swap swap = m_Handoff.Publish(next.get());
  const ClockTicks deadline = ClockNow() + std::chrono::duration_cast<ClockTicks>(kHandoffWait);
  const bool left = m_Handoff.AwaitLeft(swap, [deadline]() { return ClockNow() > deadline; });
  std::unique_ptr<Playing> given_up = std::exchange(m_Playing, std::move(next));
  if (!left) {
    prvsly::LogLine(kLogSource, LogWarning) << "Sound output kept: core 1 has not left it";
    m_Kept.Keep(std::move(given_up));
    return;
  }
  // Every use that found a kept output started before this swap, and this
  // swap has seen them all leave. Only outputs whose write job and driver
  // are both idle are destroyed.
  m_Kept.DropIdle([](const Playing &kept) { return kept.write_job.Idle() && !kept.device->IsActive(); });
  if (given_up != nullptr) {
    while (!given_up->write_job.Idle()) {
    }
    if (!Stop(*given_up->device)) {
      prvsly::LogLine(kLogSource, LogWarning) << "Sound output kept: it has not stopped";
      m_Kept.Keep(std::move(given_up));
    }
  }
}

void Pi4Sound::TakeUsb(CUSBAudioStreamingDevice &usb) {
  m_pUsb = &usb;
  usb.RegisterRemovedHandler(UsbRemovedHandler, this);
}

void Pi4Sound::UsbRemovedHandler(CDevice * /*device*/, void *context) {
  // Circle's own driver hears the removal too, and stops itself; the output
  // playing on it is given up in the next Attach(), outside
  // UpdatePlugAndPlay(), once core 1 has left it.
  static_cast<Pi4Sound *>(context)->m_pUsb = nullptr;
}

bool Pi4Sound::Initialize(CInterruptSystem *interrupt, int volume, Output output, prvsly::Workers &workers) {
  m_nGain = std::clamp(volume, 0, kVolumeMax) * kFullGain / kVolumeMax;
  m_pWorkers = &workers;
  m_pInterrupt = interrupt;
  m_Choice = output;

  // The USB host controller has started before this (Kernel::Start in
  // boards/raspberry-pi/kernel/pi_kernel.cpp), as Circle's USB audio driver
  // needs, so the devices plugged in at start are there.
  CUSBAudioStreamingDevice *usb = FindUsbOutput(*CDeviceNameService::Get());
  return TryOutputs(prvsly::SoundOutputOrder(output, ThisBoard(usb != nullptr)), usb);
}

void Pi4Sound::Attach(CDeviceNameService &names) {
  if (!prvsly::FollowsUsb(m_Choice)) {
    return;
  }
  // The removed handler has reset m_pUsb where the USB sound device playing
  // is gone; one not taken yet is looked for, on any socket.
  const bool usb_gone = m_pUsb == nullptr && m_Playing != nullptr && m_Playing->state.port == prvsly::SoundPort::Usb;
  CUSBAudioStreamingDevice *usb = m_pUsb == nullptr ? FindUsbOutput(names) : nullptr;
  const prvsly::SoundSwitch change = prvsly::SoundSwitchOrder(m_Choice, ThisBoard(usb != nullptr), usb_gone);
  if (change.drop) {
    prvsly::LogLine(kLogSource, LogNotice) << m_Playing->state.name.View() << " removed";
    Play(nullptr);
  }
  TryOutputs(change.order, usb);
}

void Pi4Sound::FollowDisplay(ClockTicks now) {
  if (m_Playing == nullptr || m_Playing->state.port != prvsly::SoundPort::Hdmi) {
    return;
  }
  if (!m_DisplayGone.Update(!Pi4HdmiSound::DisplayOn(m_Playing->hdmi), now)) {
    return;
  }
  prvsly::LogLine(kLogSource, LogNotice) << m_Playing->state.name.View() << ": the display is gone";
  TryOutputs(prvsly::DisplayGoneOrder(m_Choice, ThisBoard(false)), nullptr);
}

void Pi4Sound::DisplayCame(unsigned port) {
  const bool hdmi_plays = m_Playing != nullptr && m_Playing->state.port == prvsly::SoundPort::Hdmi;
  const prvsly::SoundPlaying playing{.port = m_Playing == nullptr ? std::nullopt : m_Playing->state.port,
                                     .on_display = hdmi_plays && m_Playing->hdmi == port};
  TryOutputs(prvsly::DisplayCameOrder(m_Choice, ThisBoard(false), playing), nullptr, port);
}

prvsly::SoundState Pi4Sound::State() {
  if (CMultiCoreSupport::ThisCore() == prvsly::kKernelCore) {
    return m_Playing == nullptr ? prvsly::SoundState{} : m_Playing->state;
  }
  const prvsly::Handoff<Playing>::Use use(m_Handoff);
  const Playing *playing = use.Get();
  return playing == nullptr ? prvsly::SoundState{} : playing->state;
}

unsigned Pi4Sound::Open(const Opening &opening) {
  const prvsly::Handoff<Playing>::Use use(m_Handoff);
  const Playing *playing = use.Get();
  const bool plays = playing != nullptr && playing->device->IsActive();
  if (!plays && !prvsly::FollowsUsb(m_Choice)) {
    return 0;
  }
  m_nChannels = opening.channels == static_cast<int>(kStereo) ? kStereo : 1;
  const prvsly::SoundQueue queue =
      prvsly::LatencyQueue(kQueue, plays ? &playing->queue : nullptr, m_Choice == Output::Auto);
  m_nLatency = prvsly::KeptLatencyFrames(opening.latency_frames, queue);
  return kSampleRate;
}

unsigned Pi4Sound::FreeFrames() {
  const prvsly::Handoff<Playing>::Use use(m_Handoff);
  const Playing *playing = use.Get();
  if (playing == nullptr || !playing->device->IsActive()) {
    return prvsly::SilentFreeFrames(m_nLatency);
  }
  // The waiting samples first: the write job takes them from there only once
  // the driver has them, so a frame on its way counts twice, never not at all.
  const auto waiting = static_cast<unsigned>(playing->pending.Held() / kStereo);
  const unsigned queued = playing->device->GetQueueFramesAvail() + waiting;
  return queued >= m_nLatency ? 0 : m_nLatency - queued;
}

void Pi4Sound::Write(const std::int16_t *samples, unsigned frames) {
  const prvsly::Handoff<Playing>::Use use(m_Handoff);
  Playing *playing = use.Get();
  if (playing == nullptr || !playing->device->IsActive() || samples == nullptr || m_pWorkers == nullptr) {
    return;
  }
  const std::span<const std::int16_t> written{samples, std::size_t{frames} * m_nChannels};
  if (m_nChannels == kStereo) {
    Pend(*playing, written);
  } else {
    // The queue takes stereo; mono samples go to both sides.
    std::array<std::int16_t, std::size_t{kWriteFrames} * kStereo> buffer{};
    for (std::size_t done = 0; done < frames;) {
      const std::size_t count = std::min<std::size_t>(frames - done, kWriteFrames);
      for (std::size_t frame = 0; frame < count; frame++) {
        const std::int16_t sample = prvsly::At(written, done + frame);
        buffer.at(frame * kStereo) = sample;
        buffer.at(frame * kStereo + 1) = sample;
      }
      Pend(*playing, std::span<const std::int16_t>{buffer}.first(count * kStereo));
      done += count;
    }
  }
  m_pWorkers->Post(playing->write_job);
}

void Pi4Sound::Playing::WriteJob::Run() { m_pPlaying->sound->WriteOut(*m_pPlaying); }

void Pi4Sound::Pend(Playing &playing, std::span<const std::int16_t> stereo) {
  // Core 1 alone adds, so the room it reads is at most what there is.
  const std::size_t room = kPendingPlaces - 1 - playing.pending.Held();
  const std::size_t fits = std::min(stereo.size(), room - room % kStereo);
  static_cast<void>(playing.pending.PushAll(stereo.first(fits)));
}

void Pi4Sound::WriteOut(Playing &playing) {
  std::array<std::int16_t, std::size_t{kWriteFrames} * kStereo> buffer{};
  for (std::size_t count = playing.pending.Peek(buffer); count > 0; count = playing.pending.Peek(buffer)) {
    const std::span<std::int16_t> piece = std::span{buffer}.first(count);
    for (std::int16_t &sample : piece) {
      sample = static_cast<std::int16_t>(sample * m_nGain / kFullGain);
    }
    {
      const prvsly::profiler::Step write{prvsly::profiler::Mark::SoundWrite};
      playing.device->Write(piece.data(), piece.size_bytes());
    }
    playing.pending.Drop(count);
  }
}
