/**
 * @file sound_calls.cpp
 * @brief Previous's sound calls, and the NeXT's sound output (`next_sound.h`).
 *
 * Previous's SDL front end plays through an SDL audio stream
 * (`src/gui-sdl/sdlaudio.c`); here the NeXT's sound goes to the machine's
 * output (`host/sound_output.h`) as soon as its DMA hands a piece over
 * (`Audio_Output_Queue_Put()`), converted to the output's rate and turned
 * down to the volume, and Previous is told how full the output is
 * (`Audio_Output_Queue_Size()`), which paces the NeXT's sound to the output
 * (`sound_pacing.hpp`). The NeXT's microphone and the DSP's input are
 * silence. Only the emulator's thread calls these; Previous's `snd.c` calls
 * the `Audio_*` ones.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/sound/next_sound.h"

#include "core/memory/span_at.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"
#include "emulator/previous/profile/profile.h"
#include "emulator/previous/sound/sound_pacing.hpp"
#include "host/clock.h"
#include "host/log.h"
#include "host/settings.h"
#include "host/sound_output.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

#include <configuration.h>
// Previous's audio.h declares C functions without saying so.
extern "C" {
#include <audio.h>
}

namespace {

/// The milliseconds a second has: `1000`. `audio_buffer_ms` becomes frames
/// at `PRVSLY_SOUND_LATENCY_RATE` by it.
constexpr unsigned kMillisecondsPerSecond = 1000;
/// The frames turned down to the volume at a time: `1024`, so a write below
/// full volume reaches the output in parts of at most this.
constexpr std::size_t kWriteFrames = 1024;
/// The frames of silence written at a time: `2048`.
constexpr std::size_t kSilenceFrames = 2048;
/// The test tone's pitch: `440.0` Hz, the A above middle C.
constexpr double kToneHz = 440.0;
/// Its loudness: `12000.0` of `32767`, before the volume.
constexpr double kToneAmplitude = 12000.0;
/// Its length: `2` seconds, at the rate it is made at.
constexpr unsigned kToneSeconds = 2;
/// The wait while the output is full: `1000` microseconds, 1 ms, before the
/// test tone looks again.
constexpr unsigned kToneWaitUs = 1000;
/// A sine's full turn, in radians: 2 pi. The test tone's phase stays below
/// it.
constexpr double kFullTurn = 2.0 * std::numbers::pi;

/** @brief The NeXT's sound; only the emulator's thread touches it. */
struct NextSound {
  /// The output's pace: its rate and the latency it keeps, from
  /// `prvsly_next_sound_open()`; rate `0`, no output, at the start.
  prvsly::SoundPacing pacing;
  /// Whether Previous plays sound: `true` from `Audio_Output_Enable(true)`
  /// with Previous's `bEnableSound` on, `false` at the start, after
  /// `Audio_Output_UnInit()` and with it off. While `false`, the NeXT's
  /// pieces are dropped and Previous hears the output as empty.
  bool playing = false;
  /// The volume, `0` to `PRVSLY_SETTING_VOLUME_MAX`; `-1` at the start,
  /// below `0` until `prvsly_next_volume()` reads the setting.
  int volume = -1;
  /// Whether the log heard of dropped sound, which it hears once a run;
  /// `false` at the start.
  bool told_dropped = false;
  /// A piece at the output's rate, up to `prvsly::kSoundPieceFramesMax`
  /// frames.
  std::array<std::int16_t, prvsly::kSoundPieceFramesMax * prvsly::kSoundChannels> stretched{};
  /// Frames turned down to the volume, up to `kWriteFrames`.
  std::array<std::int16_t, kWriteFrames * prvsly::kSoundChannels> scaled{};
  /// Silence, `kSilenceFrames` frames of `0`.
  std::array<std::int16_t, kSilenceFrames * prvsly::kSoundChannels> silence{};
};

/// The NeXT's sound.
NextSound s_Sound;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one sound, see above

/**
 * @brief The frames a span of interleaved samples holds.
 * @param samples The samples, `prvsly::kSoundChannels` a frame.
 * @return The frames, rounded down.
 */
unsigned FramesOf(std::span<const std::int16_t> samples) {
  return static_cast<unsigned>(samples.size() / prvsly::kSoundChannels);
}

/**
 * @brief Writes frames to the output at the volume, and adds the time it
 *        took to the profile.
 *
 * At full volume the frames go as they are; below it they are turned down
 * in parts of `kWriteFrames` (`prvsly::ScaleVolume()`).
 *
 * @param samples The frames, interleaved, no more than the output has room
 *        for.
 */
void Write(std::span<const std::int16_t> samples) {
  const double start = prvsly_time();
  const auto volume = static_cast<unsigned>(prvsly_next_volume());
  if (volume >= PRVSLY_SETTING_VOLUME_MAX) {
    prvsly_sound_write(samples.data(), FramesOf(samples));
  } else {
    while (!samples.empty()) {
      const std::size_t count = std::min(samples.size(), s_Sound.scaled.size());
      const std::span<std::int16_t> scaled = std::span{s_Sound.scaled}.first(count);
      std::ranges::copy(samples.first(count), scaled.begin());
      prvsly::ScaleVolume(scaled, volume, PRVSLY_SETTING_VOLUME_MAX);
      prvsly_sound_write(scaled.data(), FramesOf(scaled));
      samples = samples.subspan(count);
    }
  }
  prvsly_profile_add(PRVSLY_PROFILE_SOUND, prvsly_time() - start);
}

/**
 * @brief Plays a piece of the NeXT's sound at the output's pace.
 *
 * The piece becomes as many frames as `prvsly::SoundPacing::Frames()` says,
 * converted to them (`prvsly::ResampleFrames()`). What does not fit in the
 * output's room is dropped, and the first time in a run the log hears
 * `"sound: no room, "` with the frames dropped.
 *
 * @param samples The piece, at most `prvsly::kSoundPieceFrames` frames at
 *        44.1 kHz.
 */
void Play(std::span<const std::int16_t> samples) {
  const unsigned free = prvsly_sound_free_frames();
  const unsigned want = s_Sound.pacing.Frames(FramesOf(samples), {.free = free});
  if (want != FramesOf(samples)) {
    const std::span<std::int16_t> stretched = std::span{s_Sound.stretched}.first(want * prvsly::kSoundChannels);
    prvsly::ResampleFrames(samples, stretched);
    samples = stretched;
  }
  unsigned frames = want;
  if (frames > free) {
    // No room at all: the NeXT is far ahead.
    if (!s_Sound.told_dropped) {
      prvsly::TextLine line;
      line << "sound: no room, " << (frames - free) << " frames dropped";
      prvsly_log(line.CString());
      s_Sound.told_dropped = true;
    }
    frames = free;
  }
  if (frames > 0) {
    Write(samples.first(frames * prvsly::kSoundChannels));
  }
}

/**
 * @brief Fills a piece with the test tone, carrying on from where the last
 *        one ended.
 * @param samples The piece, interleaved; both channels get the tone, from
 *        `-12000` to `12000` (`kToneAmplitude`).
 * @param phase The tone's phase, from `0` up to `kFullTurn`, carried on; `0`
 *        for the first piece.
 * @param step The phase from one frame to the next: `kFullTurn` times
 *        `kToneHz` over the rate the tone is made at.
 */
void Tone(std::span<std::int16_t> samples, double &phase, double step) {
  for (std::size_t frame = 0; frame < samples.size() / prvsly::kSoundChannels; ++frame) {
    const auto value = static_cast<std::int16_t>(std::sin(phase) * kToneAmplitude);
    for (std::size_t channel = 0; channel < prvsly::kSoundChannels; ++channel) {
      prvsly::At(samples, (frame * prvsly::kSoundChannels) + channel) = value;
    }
    phase = std::fmod(phase + step, kFullTurn);
  }
}

}  // namespace

extern "C" {

unsigned prvsly_next_sound_open() {
  const auto milliseconds = static_cast<unsigned>(
      std::clamp(prvsly_setting_int(PRVSLY_SETTING_AUDIO_BUFFER_MS, PRVSLY_SETTING_AUDIO_BUFFER_MS_DEFAULT),
                 PRVSLY_SETTING_AUDIO_BUFFER_MS_MIN, PRVSLY_SETTING_AUDIO_BUFFER_MS_MAX));
  const unsigned rate = prvsly_sound_open(prvsly::kNextSoundRate, static_cast<int>(prvsly::kSoundChannels),
                                          PRVSLY_SOUND_LATENCY_RATE * milliseconds / kMillisecondsPerSecond);
  // Paced by the latency the output keeps, which can differ from the one
  // asked for: the pacing reads the output's fill as that latency less
  // prvsly_sound_free_frames(), and against any other it is wrong by the
  // difference (host/sound_output.h).
  s_Sound.pacing.Open({.rate = rate, .latency = prvsly_sound_latency_frames()});
  if (rate == 0) {
    prvsly_log("sound: no output");
  }
  return rate;
}

void prvsly_next_sound_feed_silence() {
  unsigned frames = s_Sound.pacing.SilenceFrames({.free = prvsly_sound_free_frames()});
  while (frames > 0) {
    const auto count = static_cast<unsigned>(std::min<std::size_t>(frames, kSilenceFrames));
    prvsly_sound_write(s_Sound.silence.data(), count);
    frames -= count;
  }
}

void prvsly_next_sound_test_tone(int next_way) {
  if (s_Sound.pacing.Rate() == 0) {
    return;
  }
  const unsigned rate = next_way != 0 ? prvsly::kNextSoundRate : s_Sound.pacing.Rate();
  const unsigned total = rate * kToneSeconds;
  const double step = kFullTurn * kToneHz / rate;
  double phase = 0.0;
  std::array<std::int16_t, prvsly::kSoundPieceFrames * prvsly::kSoundChannels> piece{};
  prvsly::TextLine line;
  line << "sound: test tone, 440 Hz at " << rate << " Hz" << (next_way != 0 ? " (the NeXT's way)" : "");
  prvsly_log(line.CString());
  unsigned done = 0;
  while (done < total) {
    const auto frames = static_cast<unsigned>(std::min<std::size_t>(total - done, prvsly::kSoundPieceFrames));
    const bool full = next_way != 0 ? s_Sound.pacing.QueuedBytes({.free = prvsly_sound_free_frames()}) > 0
                                    : prvsly_sound_free_frames() < frames;
    if (full) {
      prvsly_sleep_us(kToneWaitUs);
      continue;
    }
    const std::span<std::int16_t> samples = std::span{piece}.first(frames * prvsly::kSoundChannels);
    Tone(samples, phase, step);
    if (next_way != 0) {
      Play(samples);
    } else {
      Write(samples);
    }
    done += frames;
  }
}

int prvsly_next_volume() {
  if (s_Sound.volume < 0) {
    s_Sound.volume = std::clamp(prvsly_setting_int(PRVSLY_SETTING_VOLUME, PRVSLY_SETTING_VOLUME_DEFAULT), 0,
                                PRVSLY_SETTING_VOLUME_MAX);
  }
  return s_Sound.volume;
}

void prvsly_next_set_volume(int volume) {
  s_Sound.volume = std::clamp(volume, 0, PRVSLY_SETTING_VOLUME_MAX);
  prvsly::TextLine text;
  text << s_Sound.volume;
  if (prvsly_setting_set(PRVSLY_SETTING_VOLUME, text.CString()) == 0 || prvsly_settings_save() == 0) {
    prvsly_log("sound: cannot save " PRVSLY_SETTING_VOLUME "= in " PRVSLY_SETTINGS_FILE);
  }
}

/**
 * @brief Previous opens its output; it plays 44.1 kHz stereo.
 *
 * Previous's `snd.c` calls it with `2` and `44100` as it lets the NeXT run
 * with sound on. Anything else is logged, as `"sound: Previous asks for "`,
 * and the sound is still taken as 44.1 kHz stereo.
 *
 * @param channels Its channels: `2`, `prvsly::kSoundChannels`, expected.
 * @param freq Its sample rate: `44100`, `prvsly::kNextSoundRate`, expected.
 */
void Audio_Output_Init(int channels, int freq) {
  if (channels != static_cast<int>(prvsly::kSoundChannels) || freq != static_cast<int>(prvsly::kNextSoundRate)) {
    prvsly::TextLine line;
    line << "sound: Previous asks for " << freq << " Hz and " << channels << " channel(s), not 44100 Hz stereo";
    prvsly_log(line.CString());
  }
}

/** @brief Previous closes its output, as it pauses the NeXT (`sound_pause`
 *         in `snd.c`): nothing is played until it is enabled again. */
void Audio_Output_UnInit() {
  s_Sound.playing = false;
}

/**
 * @brief Previous starts or stops playing; it plays only where the sound
 *        setting is on.
 *
 * Previous's `bEnableSound` is the `sound` setting, read as the emulator
 * starts (`StartupSettings` in
 * `emulator/previous/machine/machine_settings.cpp`).
 *
 * @param bEnable `true` to play, as `snd.c` asks when the NeXT starts its
 *        sound; `false` to stop.
 */
void Audio_Output_Enable(bool bEnable) {
  s_Sound.playing = bEnable && ConfigureParams.Sound.bEnableSound;
}

/**
 * @brief A piece of the NeXT's sound, played at once.
 *
 * Previous's `snd.c` hands each piece its sound DMA sends, after its own
 * volume and de-emphasis. It is played in parts of
 * `prvsly::kSoundPieceFrames` frames. Nothing is played while Previous
 * doesn't play sound or there is no output.
 *
 * @param data 16-bit big endian stereo frames; `NULL` plays nothing.
 * @param len Their bytes, from `1` up; a part frame at the end is dropped,
 *        and `0` or less plays nothing.
 */
void Audio_Output_Queue_Put(uint8_t *data, int len) {
  if (!s_Sound.playing || s_Sound.pacing.Rate() == 0 || data == nullptr || len <= 0) {
    return;
  }
  std::span<const std::uint8_t> bytes{data, static_cast<std::size_t>(len) / prvsly::kNextFrameBytes * prvsly::kNextFrameBytes};
  std::array<std::int16_t, prvsly::kSoundPieceFrames * prvsly::kSoundChannels> piece{};
  while (!bytes.empty()) {
    const std::size_t frames = std::min(bytes.size() / prvsly::kNextFrameBytes, prvsly::kSoundPieceFrames);
    const std::span<std::int16_t> samples = std::span{piece}.first(frames * prvsly::kSoundChannels);
    prvsly::FromBigEndian(bytes.first(frames * prvsly::kNextFrameBytes), samples);
    Play(samples);
    bytes = bytes.subspan(frames * prvsly::kNextFrameBytes);
  }
}

/** @brief Nothing: a piece is played as soon as it comes. Previous's
 *         `snd.c` calls it while the NeXT's sound output is off
 *         (`SND_Out_Handler`). */
void Audio_Output_Queue_Flush() {}

/** @brief Nothing: nothing waits to be played. Previous's `snd.c` calls it
 *         as the NeXT starts its sound output (`snd_start_output`). */
void Audio_Output_Queue_Clear() {}

/**
 * @brief What the output holds, in the NeXT's bytes, once it is over half
 *        full, as Previous's SDL version has it: the NeXT's sound DMA waits
 *        while it isn't 0, so the sound keeps pace with the output.
 *
 * Previous's `snd.c` then waits 8 microseconds for each of the NeXT's
 * frames the bytes make before it sends the next piece (`SND_Out_Handler`).
 *
 * @return The bytes, a multiple of `prvsly::kNextFrameBytes`; `0` while the
 *         output is half full or less, without an output, and while
 *         Previous doesn't play sound.
 */
int Audio_Output_Queue_Size() {
  return s_Sound.playing ? s_Sound.pacing.QueuedBytes({.free = prvsly_sound_free_frames()}) : 0;
}

/** @brief Nothing: the NeXT's microphone is silent, whatever channels and
 *         rate Previous's `snd.c` asks for. */
void Audio_Input_InitAndEnable(int /*channels*/, int /*freq*/) {}

/** @brief Nothing: the microphone is silent. */
void Audio_Input_UnInit() {}

/**
 * @brief A sample of the microphone, which is silent.
 * @param sample Where `0` goes.
 * @return `0`, which Previous's `snd.c` takes as a sample given, so the
 *         NeXT records silence; `-1` would mean none waits.
 */
int Audio_Input_Buffer_Get(int16_t *sample) {
  *sample = 0;
  return 0;
}

/**
 * @brief The microphone's bytes waiting.
 * @return `0`, so `snd.c` never hurries to catch up with the microphone,
 *         which it does above `8192`.
 */
int Audio_Input_Buffer_Size() {
  return 0;
}

/** @brief Nothing: the DSP's input is silent, whatever channels and rate
 *         Previous's `snd.c` asks for. */
void Audio_DSP_InitAndEnable(int /*channels*/, int /*freq*/) {}

/** @brief Nothing: the DSP's input is silent. */
void Audio_DSP_UnInit() {}

/**
 * @brief A sample of the DSP's input, which is silent.
 * @param sample Where `0` goes.
 * @return `0`, which Previous's `snd.c` takes as a sample given, so the DSP
 *         receives silence; any other value would mean none waits.
 */
int Audio_DSP_Buffer_Get(int16_t *sample) {
  *sample = 0;
  return 0;
}

}  // extern "C"
