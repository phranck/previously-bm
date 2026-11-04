/**
 * @file sound_output.hpp
 * @brief The Pi 4's and 5's sound, without the VideoCore firmware.
 *
 * Circle's HDMI sound driver, adapted for either HDMI port
 * (`hdmi_sound_device.hpp`), sends the samples to the port the display is
 * on by DMA; or Circle's PWM sound driver (`CPWMSoundBaseDevice`) plays them
 * on the Pi 4 B's headphone jack. The emulator's samples wait in a queue of
 * their own (`Write()`), and a job on one of the worker cores
 * (`boards/raspberry-pi/circle/workers.hpp`) applies the gain and writes them
 * into the driver's queue, so core 1 only copies them.
 *
 * Sources:
 *  - Circle, `include/circle/sound/hdmisoundbasedevice.h` and
 *    `lib/sound/hdmisoundbasedevice.cpp` (R. Stange, GPL 3): the HDMI
 *    driver; HDMI0 only on the Pi 4, chunk sizes in multiples of 384
 *    samples; `Start()` fails when the display takes no audio ("Requires
 *    HDMI display with audio support").
 *  - Circle, `include/circle/sound/pwmsoundbasedevice.h` and
 *    `lib/sound/pwmsoundbasedevice.cpp`: the PWM driver, on the Pi 4 PWM1
 *    clocked at 125 MHz (so 125 MHz / 48 kHz = 2604 steps, about 11 bits);
 *    the chunk size counts words, two per stereo frame;
 *    `lib/machineinfo.cpp`: its pins on the Pi 4 are GPIO 40 and 41, the
 *    headphone jack's; `README.md`: "PWM sound output (on headphone jack)".
 *  - Raspberry Pi 400, 5, 500 and 500+ product briefs: no headphone jack
 *    (Circle's `README.md`: PWM sound on the Pi 5 only "with adapter").
 *  - Circle, `include/circle/sound/soundbasedevice.h`: the queue
 *    (`AllocateQueueFrames`, `SetWriteFormat`, `Write`,
 *    `GetQueueFramesAvail`) and the rule that only `Write()`,
 *    `GetQueueFramesAvail()` and `IsActive()` may be called on other cores
 *    than core 0.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_OUTPUT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_OUTPUT_HPP_

#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/workers.hpp"
#include "boards/raspberry-pi/sound/sound_latency.hpp"
#include "core/concurrency/spsc_queue.hpp"
#include "core/concurrency/work_queue.hpp"

#include <circle/interrupt.h>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

/**
 * @brief The sound of a Pi 4 or Pi 5.
 *
 * `HostAv` holds one (`boards/raspberry-pi/kernel/host_av.hpp`): it starts
 * it on core 0 as the Pi starts, and the emulator opens, fills and writes it
 * on core 1 through `host/sound_output.h`. Its write job runs on a worker
 * core.
 */
class Pi4Sound {
public:
  Pi4Sound() = default;
  Pi4Sound(const Pi4Sound &) = delete;
  Pi4Sound &operator=(const Pi4Sound &) = delete;
  Pi4Sound(Pi4Sound &&) = delete;
  Pi4Sound &operator=(Pi4Sound &&) = delete;
  ~Pi4Sound() = default;

  /// The samples a second every output plays: `48000`, `prvsly::kPiSoundRate`
  /// (`sound_latency.hpp`). `Open()` returns it, and `HostAv::MatchRate`
  /// passes it to the display for HDMI's audio clock.
  static constexpr unsigned kSampleRate = prvsly::kPiSoundRate;

  /**
   * @brief Where the sound goes: the `audio_out` setting, as
   *        `HostAv`'s `SoundOutput()` in
   *        `boards/raspberry-pi/kernel/host_av_pi4.cpp` reads it.
   */
  enum class Output {
    /// HDMI, or the headphone jack if the display takes no sound and the
    /// board has one: `audio_out=auto`, the default, and anything unknown.
    Auto,
    /// HDMI, and no sound if the display takes none: `audio_out=hdmi`.
    Hdmi,
    /// The headphone jack: `audio_out=analog` or `headphones`. HDMI on the
    /// Pi 400 and 5, which have none, with a warning in the log.
    Headphones,
  };

  /**
   * @brief Starts the sound; core 0, at start up.
   *
   * HDMI goes to the port with a display on it, HDMI0 if both or neither
   * have one. The log hears `"HDMI0 sound, 48000 Hz"`, `"HDMI1 sound, ..."`
   * or `"Headphone jack sound, ..."` for the output that plays, and a
   * warning for each that doesn't start.
   *
   * @param interrupt Circle's interrupt system, for the DMA.
   * @param volume `0` to `100` percent; outside that, the nearer end. `HostAv`
   *        passes `100` (`kFullVolume`), since the emulator turns its samples
   *        down to the `volume` setting itself, so the samples go out as
   *        they come.
   * @param output Where the sound goes.
   * @param workers The work queue the write job goes to; it outlives the
   *        sound.
   * @return `true` once an output plays; `false` if none does, and the
   *         emulator then runs without sound.
   */
  bool Initialize(CInterruptSystem *interrupt, int volume, Output output, prvsly::Workers &workers);

  /** @brief How the emulator writes its sound. */
  struct Opening {
    /// `2` for stereo, left first; any other value counts as `1`, mono,
    /// which goes to both sides. `1` by default; the emulator passes `2`.
    int channels = 1;
    /// How much sound to keep queued, in frames at
    /// `PRVSLY_SOUND_LATENCY_RATE`, any; `0` by default. The emulator passes
    /// the `audio_buffer_ms` setting, `882` to `22050` frames.
    unsigned latency_frames = 0;
  };

  /**
   * @brief Opens the sound for the emulator; core 1 (see
   *        `host/sound_output.h`).
   * @param opening Its channels and latency. The latency kept is
   *        `prvsly::KeptLatencyFrames()` of it, at least two DMA transfers
   *        and at most what the queue holds.
   * @return The sample rate, `kSampleRate`; or `0` without an output
   *         playing, and the emulator then plays nothing.
   */
  unsigned Open(const Opening &opening);

  /**
   * @brief The latency kept since `Open()`, which `FreeFrames()` fills to;
   *        core 1.
   * @return Frames at `kSampleRate`; `0` until `Open()` found an output
   *         playing.
   */
  [[nodiscard]] unsigned LatencyFrames() const { return m_nLatency; }

  /**
   * @brief How much more the emulator may write now; core 1.
   * @return Frames, to keep the queue at the latency asked for: the latency
   *         less what the driver's queue and the samples waiting for the
   *         write job hold, `0` once they hold that much and without an
   *         output playing.
   */
  unsigned FreeFrames();

  /**
   * @brief Queues the emulator's samples as stereo for the write job, and
   *        posts it; core 1. Nothing is queued without an output playing.
   * @param samples Its samples, interleaved if stereo, at least @p frames
   *        times the channels of them; `nullptr` writes nothing.
   * @param frames How many frames, at most what `FreeFrames()` gave; what
   *        the queue has no room for is dropped, here or by Circle's driver.
   */
  void Write(const std::int16_t *samples, unsigned frames);

private:
  /** @brief The job that writes the waiting samples into the driver's queue (`Pi4Sound::WriteOut()`). */
  class WriteJob final : public prvsly::Job {
  public:
    /**
     * @brief The job of a sound.
     * @param sound The sound whose samples it writes; it outlives the job.
     */
    explicit WriteJob(Pi4Sound &sound) : m_pSound(&sound) {}

    /** @brief Writes every waiting sample out; a worker core. */
    void Run() override { m_pSound->WriteOut(); }

  private:
    Pi4Sound *m_pSound;  ///< The sound, from the constructor; never null.
  };

  /// This board's queue and DMA transfer (`sound_latency.hpp`): the Pi 5's,
  /// `1536` frames a transfer, with `RASPPI` `5`, else the Pi 4's, `384`;
  /// both queues hold `24000` frames.
#if RASPPI >= 5
  static constexpr prvsly::SoundQueue kQueue = prvsly::kPi5SoundQueue;
#else
  static constexpr prvsly::SoundQueue kQueue = prvsly::kPi4SoundQueue;
#endif
  /// The driver's queue takes stereo: `2` channels, signed 16-bit. A mono
  /// frame from the emulator goes to both.
  static constexpr unsigned kStereo = 2;
  /// Samples per DMA transfer, which is how Circle's drivers count one: two
  /// to a stereo frame, so `768` on the Pi 4 and `3072` on the Pi 5. The HDMI
  /// driver takes it as its chunk size, the PWM driver likewise.
  static constexpr unsigned kTransferSamples = kQueue.transfer_frames * kStereo;
  /// The places of the samples waiting for the write job: the power of two
  /// above the driver's queue's frames as stereo samples, `65536`, so it holds
  /// `65535` samples, more than the `48000` of the most latency kept.
  static constexpr std::size_t kPendingPlaces = std::bit_ceil(std::size_t{kQueue.frames} * kStereo + 1);

  /**
   * @brief Starts an output's driver: allocates its queue for
   *        `kQueue.frames`, has it take signed 16-bit stereo, and starts it.
   *        Until the emulator writes, the driver sends silence.
   * @param device The driver.
   * @param name For the log: `"HDMI0"`, `"HDMI1"` or `"Headphone jack"`.
   * @return `true` once it plays, and it is the output from then on;
   *         `false` if its queue can't be allocated or it doesn't start, and
   *         it is dropped then.
   */
  bool Start(std::unique_ptr<CSoundBaseDevice> device, const char *name);

  /**
   * @brief Queues stereo samples for the write job, as many as there is room
   *        for, and drops the rest; core 1.
   * @param stereo The samples, whole stereo frames, left first.
   */
  void Pend(std::span<const std::int16_t> stereo);

  /**
   * @brief Applies the gain to the waiting samples and writes them into the
   *        driver's queue, `kWriteFrames` at a time, until none waits; the
   *        write job, on a worker core.
   *
   * Each piece is taken from the waiting samples only once the driver has it,
   * so `FreeFrames()` counts it as queued all the while. What the driver's
   * queue has no room for is dropped by the driver.
   */
  void WriteOut();

  /// The output playing; none at the start and without one.
  std::unique_ptr<CSoundBaseDevice> m_Device;
  /// What the emulator writes: `1` or `2` channels, from `Open()`; `1` at
  /// the start.
  unsigned m_nChannels = 1;
  /// Frames to keep queued, at `kSampleRate`, from `Open()`; `0` at the
  /// start.
  unsigned m_nLatency = 0;
  /// The gain each sample is multiplied by over `256`: `0`, silent, to
  /// `256`, full volume, from `Initialize()`'s volume; `0` at the start.
  /// `HostAv` passes full volume, so it is `256`.
  int m_nGain = 0;
  /// The work queue the write job goes to, from `Initialize()`; `nullptr`
  /// until then, and `Write()` then queues nothing.
  prvsly::Workers *m_pWorkers = nullptr;
  /// The stereo samples core 1 queued and the write job has not written yet,
  /// `kPendingPlaces` places; empty at the start. Core 1 is its one writer,
  /// and the write job, which never runs on two cores at once, its one reader.
  input::SpscQueue<std::int16_t, kPendingPlaces> m_Pending;
  /// The job that writes `m_Pending` out; idle at the start.
  WriteJob m_WriteJob{*this};
};

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_OUTPUT_HPP_
