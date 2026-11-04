/**
 * @file sound_pace.cpp
 * @brief The desktop simulator's sound output: see `sound_pace.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/sound/sound_pace.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly::desktop {

namespace {

/// The seconds of sound written before the output running dry counts as an
/// underrun: `1`, since the emulator fills the queue only once it runs.
/// Until more than that many seconds' frames are written, `Play()` neither
/// counts nor reports a queue that runs dry.
constexpr unsigned kUnderrunsAfterSeconds = 1;
/// The seconds written before the queue's fill counts: `2`. Until more than
/// that many seconds' frames are written, `Write()` leaves
/// `SoundStatistics::min_fill` and `max_fill` as they are.
constexpr unsigned kFillAfterSeconds = 2;
/// What `SoundStatistics::min_fill` starts at: `1e9` frames, more than any
/// queue holds, so the first fill counted replaces it. A report before
/// two seconds of sound shows it.
constexpr double kNoFillYet = 1e9;

}  // namespace

void SoundPace::Open(const SoundFormat &format, double now) {
  m_Format = format;
  m_nCapacity = static_cast<unsigned>(std::uint64_t{format.latency_frames} * format.rate / kLatencyRate);
  m_fQueued = 0.0;
  m_fLast = now;
  m_fChunkDue = 0.0;
  m_Statistics = SoundStatistics{.min_fill = kNoFillYet};
}

double SoundPace::Play(double now) {
  double played = (now - m_fLast) * m_Format.rate;
  m_fLast = now;
  if (m_Format.chunk != 0) {
    // A whole chunk leaves the queue as the last one starts to play.
    double taken = 0.0;
    m_fChunkDue -= played;
    while (m_fChunkDue <= 0.0) {
      taken += m_Format.chunk;
      m_fChunkDue += m_Format.chunk;
    }
    played = taken;
  }
  if (played <= m_fQueued) {
    m_fQueued -= played;
    return 0.0;
  }
  const double missing = played - m_fQueued;
  m_fQueued = 0.0;
  if (!PastStart(kUnderrunsAfterSeconds)) {
    return 0.0;
  }
  ++m_Statistics.underruns;
  return missing;
}

unsigned SoundPace::FreeFrames() const {
  const auto capacity = static_cast<double>(m_nCapacity);
  return m_fQueued >= capacity ? 0 : static_cast<unsigned>(capacity - m_fQueued);
}

void SoundPace::Write(std::span<const std::int16_t> samples, unsigned frames) {
  const std::span<const std::int16_t> written =
      samples.first(std::min<std::size_t>(samples.size(), std::size_t{frames} * m_Format.channels));
  if (!written.empty()) {
    const std::int16_t first = written.front();
    m_Statistics.changing += std::ranges::count_if(written, [first](std::int16_t sample) { return sample != first; });
    if (std::ranges::any_of(written, [](std::int16_t sample) { return sample != 0; })) {
      m_Statistics.sound += frames;
    }
  }
  if (PastStart(kFillAfterSeconds)) {
    m_Statistics.min_fill = std::min(m_Statistics.min_fill, m_fQueued);
  }
  m_fQueued += frames;
  m_Statistics.written += frames;
  ++m_Statistics.writes;
  if (PastStart(kFillAfterSeconds)) {
    m_Statistics.max_fill = std::max(m_Statistics.max_fill, m_fQueued);
  }
}

bool SoundPace::PastStart(unsigned seconds_written) const {
  return m_Statistics.written > static_cast<long>(m_Format.rate) * static_cast<long>(seconds_written);
}

}  // namespace prvsly::desktop
