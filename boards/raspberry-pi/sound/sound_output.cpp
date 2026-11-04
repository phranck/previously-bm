/**
 * @file sound_output.cpp
 * @brief The Pi 4's and 5's sound: see `sound_output.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/sound/sound_output.hpp"

#include "boards/raspberry-pi/sound/hdmi_sound_device.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>
#include <circle/machineinfo.h>
#include <span>

namespace {

/// The name the sound's lines carry in the log: `"sound"`, before which
/// output plays, the queue that can't be allocated, an output that doesn't
/// start, and a missing headphone jack.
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

}  // namespace

bool Pi4Sound::Start(std::unique_ptr<CSoundBaseDevice> device, const char *name) {
  // Everything but Write(), the queue level and IsActive() has to happen on
  // core 0 (Circle's soundbasedevice.h), so the device is set up and started
  // here, before the emulator runs; the write job and core 1 use only those.
  // Until the emulator writes, the driver sends silence.
  if (!device->AllocateQueueFrames(kQueue.frames)) {
    prvsly::LogLine(kLogSource, LogError) << "Cannot allocate the sound queue";
    return false;
  }
  device->SetWriteFormat(SoundFormatSigned16, kStereo);
  if (!device->Start()) {
    prvsly::LogLine(kLogSource, LogWarning) << "Cannot start " << name << " sound";
    return false;
  }
  m_Device = std::move(device);
  prvsly::LogLine(kLogSource, LogNotice) << name << " sound, " << kSampleRate << " Hz";
  return true;
}

bool Pi4Sound::Initialize(CInterruptSystem *interrupt, int volume, Output output, prvsly::Workers &workers) {
  m_nGain = std::clamp(volume, 0, kVolumeMax) * kFullGain / kVolumeMax;
  m_pWorkers = &workers;

#if RASPPI >= 5
  const bool has_jack = false;
#else
  const bool has_jack = CMachineInfo::Get()->GetMachineModel() != MachineModel400;
#endif
  if (output == Output::Headphones && !has_jack) {
    prvsly::LogLine(kLogSource, LogWarning) << "No headphone jack; sound goes to HDMI";
    output = Output::Hdmi;
  }

  // The HDMI port with a display on it (HDMI0 if both, or neither).
  const unsigned port = Pi4HdmiSound::ConnectedPort().value_or(0);
  if (output != Output::Headphones &&
      Start(std::make_unique<Pi4HdmiSound>(interrupt, port,
                                           HdmiSoundFormat{.sample_rate = kSampleRate, .chunk_size = kTransferSamples}),
            port == 0 ? "HDMI0" : "HDMI1")) {
    return true;
  }
  if (output == Output::Hdmi || !has_jack) {
    return false;
  }
  // The headphone jack: asked for, or HDMI takes no sound.
  return Start(std::make_unique<CPWMSoundBaseDevice>(interrupt, kSampleRate, kTransferSamples), "Headphone jack");
}

unsigned Pi4Sound::Open(const Opening &opening) {
  if (!m_Device || !m_Device->IsActive()) {
    return 0;
  }
  m_nChannels = opening.channels == static_cast<int>(kStereo) ? kStereo : 1;
  m_nLatency = prvsly::KeptLatencyFrames(opening.latency_frames, kQueue);
  return kSampleRate;
}


unsigned Pi4Sound::FreeFrames() {
  if (!m_Device || !m_Device->IsActive()) {
    return 0;
  }
  // The waiting samples first: the write job takes them from there only once
  // the driver has them, so a frame on its way counts twice, never not at all.
  const auto waiting = static_cast<unsigned>(m_Pending.Held() / kStereo);
  const unsigned queued = m_Device->GetQueueFramesAvail() + waiting;
  return queued >= m_nLatency ? 0 : m_nLatency - queued;
}

void Pi4Sound::Write(const std::int16_t *samples, unsigned frames) {
  if (!m_Device || !m_Device->IsActive() || samples == nullptr || m_pWorkers == nullptr) {
    return;
  }
  const std::span<const std::int16_t> written{samples, std::size_t{frames} * m_nChannels};
  if (m_nChannels == kStereo) {
    Pend(written);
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
      Pend(std::span<const std::int16_t>{buffer}.first(count * kStereo));
      done += count;
    }
  }
  m_pWorkers->Post(m_WriteJob);
}

void Pi4Sound::Pend(std::span<const std::int16_t> stereo) {
  // Core 1 alone adds, so the room it reads is at most what there is.
  const std::size_t room = kPendingPlaces - 1 - m_Pending.Held();
  const std::size_t fits = std::min(stereo.size(), room - room % kStereo);
  static_cast<void>(m_Pending.PushAll(stereo.first(fits)));
}

void Pi4Sound::WriteOut() {
  std::array<std::int16_t, std::size_t{kWriteFrames} * kStereo> buffer{};
  for (std::size_t count = m_Pending.Peek(buffer); count > 0; count = m_Pending.Peek(buffer)) {
    const std::span<std::int16_t> piece = std::span{buffer}.first(count);
    for (std::int16_t &sample : piece) {
      sample = static_cast<std::int16_t>(sample * m_nGain / kFullGain);
    }
    m_Device->Write(piece.data(), piece.size_bytes());
    m_Pending.Drop(count);
  }
}
