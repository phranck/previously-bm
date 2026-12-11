/**
 * @file sound_output.hpp
 * @brief The Pi 4's and 5's sound, without the VideoCore firmware.
 *
 * Circle's USB audio driver (`CUSBSoundBaseDevice`) plays the samples on a
 * USB sound device; Circle's HDMI sound driver, adapted for either HDMI port
 * (`hdmi_sound_device.hpp`), sends them to the port the display is on by
 * DMA; or Circle's PWM sound driver (`CPWMSoundBaseDevice`) plays them on the
 * Pi 4 B's headphone jack. The emulator's samples wait in a queue of their
 * own (`Write()`), and a job on one of the worker cores
 * (`boards/raspberry-pi/circle/workers.hpp`) applies the gain and writes them
 * into the driver's queue, so core 1 only copies them. With `audio_out=auto`
 * or `usb` the sound follows a USB sound device plugged in or removed while
 * the emulator runs (`Attach()`), and with `audio_out=auto` the sound leaves
 * HDMI for the headphone jack once HDMI's display is gone (`FollowDisplay()`)
 * and goes back to HDMI as a display comes (`DisplayCame()`).
 *
 * Sources:
 *  - Circle, `include/circle/sound/usbsoundbasedevice.h` and
 *    `lib/sound/usbsoundbasedevice.cpp`: the USB audio driver, made after
 *    the USB host controller starts (`CHANGELOG.md`), which plays on the
 *    first output among the streaming interfaces `"uaudio1-1"`,
 *    `"uaudio1-2"` and on (`GetStreamingDevice()`), and fails to start
 *    unless the device lists 48000 Hz as one rate of its own
 *    (`lib/usb/usbaudiostreaming.cpp`, `Setup()`, "Sample rate is not
 *    supported"). Its constructor takes the channels of the device found
 *    then, so each device plugged in gets a driver of its own. Its removed
 *    handler (`DeviceRemovedHandler()`) stops the driver and lets the device
 *    go; the driver itself lives on, and is given up here.
 *    `lib/usb/usbdevice.cpp`: each interface carries the device's product
 *    string (`CDevice::PropertyProduct`). `lib/usb/usbaudiocontrol.cpp` and
 *    `lib/numberpool.cpp`: a USB audio device takes the lowest number free,
 *    so a device plugged in again, on any socket, is `"uaudio1"` again while
 *    it is the only one.
 *  - Circle, `doc/usb-plug-and-play.txt`: core 0 calls `UpdatePlugAndPlay()`,
 *    looks the devices up by name when it returns `TRUE`, and registers a
 *    removed handler, which runs inside `UpdatePlugAndPlay()` as the device
 *    is destroyed. `lib/device.cpp`: the handlers run in the destructor of
 *    `CDevice`, after the device's own destructor.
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

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/workers.hpp"
#include "boards/raspberry-pi/sound/sound_latency.hpp"
#include "boards/raspberry-pi/sound/sound_order.hpp"
#include "core/concurrency/handoff.hpp"
#include "core/concurrency/kept.hpp"
#include "core/concurrency/spsc_queue.hpp"
#include "core/concurrency/work_queue.hpp"
#include "core/sound/sound_state.hpp"
#include "core/watch/held_signal.hpp"

#include <circle/devicenameservice.h>
#include <circle/interrupt.h>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

/**
 * @brief The sound of a Pi 4 or Pi 5.
 *
 * `HostAv` holds one (`boards/raspberry-pi/kernel/host_av.hpp`): it starts
 * it on core 0 as the Pi starts, core 0 switches its output as USB sound
 * devices come and go, and the emulator opens, fills and writes it on core 1
 * through `host/sound_output.h`. Its write job runs on a worker core.
 *
 * Core 1 reaches the output playing through a `prvsly::Handoff`
 * (`core/concurrency/handoff.hpp`): each of its calls is one use, which
 * finds the output as it starts and keeps it alive until it ends. Core 0
 * puts a new output in, or none, and stops the old one once core 1 has left
 * it and its write job is idle. An output core 1 has not left within
 * `kHandoffWait` is kept until a later handoff arrives. So no core uses an
 * output that core 0 has given up, and core 1 never waits for core 0.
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

  /// Where the sound goes: the `audio_out` setting, as `HostAv`'s
  /// `SoundOutput()` in `boards/raspberry-pi/kernel/host_av_pi4.cpp` reads
  /// it (`prvsly::SoundChoice` in `sound_order.hpp`, which says what each
  /// value tries and how it follows a USB sound device).
  using Output = prvsly::SoundChoice;

  /**
   * @brief Starts the sound; core 0, at start up, after the USB host
   *        controller.
   *
   * Tries the outputs `prvsly::SoundOutputOrder()` gives for @p output, in
   * that order, and keeps the first that plays. A USB sound device counts
   * where one is plugged in now. HDMI goes to the port with a display on it,
   * HDMI0 if both or neither have one. The log hears `"<product> sound,
   * 48000 Hz"` with a USB device's product name, `"HDMI0 sound, ..."`,
   * `"HDMI1 sound, ..."` or `"Headphone jack sound, ..."` for the output
   * that plays, a warning for each that doesn't start, and with
   * `audio_out=usb` without a USB sound device `"No USB sound device; no
   * sound until one is plugged in"`.
   *
   * @param interrupt Circle's interrupt system, for the DMA of HDMI and the
   *        headphone jack, kept for the outputs `Attach()` starts.
   * @param volume `0` to `100` percent; outside that, the nearer end. `HostAv`
   *        passes `100` (`kFullVolume`), since the emulator turns its samples
   *        down to the `volume` setting itself, so the samples go out as
   *        they come.
   * @param output Where the sound goes.
   * @param workers The work queue the write job goes to; it outlives the
   *        sound.
   * @return `true` once an output plays; `false` if none does, and the
   *         emulator then runs without sound, until a USB sound device
   *         plugged in plays where @p output follows them.
   */
  bool Initialize(CInterruptSystem *interrupt, int volume, Output output, prvsly::Workers &workers);

  /**
   * @brief Follows the USB sound devices plugged in and removed; core 0, as
   *        the kernel's loop starts and whenever USB's plug and play finds a
   *        change (`Kernel::AttachUsbDevices()`).
   *
   * With `audio_out=auto` or `usb`, as `prvsly::SoundSwitchOrder()` says: a
   * USB sound device plugged in that has not been tried yet is started, and
   * takes the sound over once it plays; the USB sound device playing, once
   * removed, is given up, the log hears `"<product> removed"`, and the next
   * output the setting has plays. With `hdmi` and `headphones` it does
   * nothing.
   *
   * @param names Circle's device names, where the USB sound devices are.
   */
  void Attach(CDeviceNameService &names);

  /// How long HDMI's display has to be gone before the sound leaves it:
  /// `1000` ms. A display switched off, or switched to another input, drops
  /// its hot plug line for good; a shorter time would also follow a bounce
  /// of the line as the cable is plugged.
  static constexpr std::chrono::milliseconds kDisplayGoneHold{1000};

  /**
   * @brief Moves the sound off HDMI once its display is gone; core 0, each
   *        round of the kernel's loop (`Kernel::Run()`).
   *
   * Does nothing unless HDMI plays. Once the display of the port it plays on
   * has been gone for `kDisplayGoneHold`, after it was seen there, the log
   * hears `"HDMI0: the display is gone"` or HDMI1's, and the outputs
   * `prvsly::DisplayGoneOrder()` gives are tried: with `audio_out=auto` the
   * headphone jack where the board has one. HDMI plays on where none is
   * tried or none starts, so the emulator's sound never stops for it. A Pi
   * started without a display moves nothing.
   *
   * @param now The time, on the kernel's clock.
   */
  void FollowDisplay(ClockTicks now);

  /**
   * @brief Moves the sound to HDMI as a display comes into a port; core 0,
   *        once `HostAv::WatchDisplays()` counts the plug.
   *
   * Tries what `prvsly::DisplayCameOrder()` gives: HDMI on @p port with
   * `audio_out=auto` unless a USB sound device plays, with `hdmi`, and with
   * `headphones` on a board without a jack. The log hears `"HDMI0 sound,
   * 48000 Hz"` or HDMI1's once it plays. The output playing plays on where
   * HDMI plays on @p port already or doesn't start.
   *
   * @param port The port the display came into: `0` for HDMI0, `1` for HDMI1.
   */
  void DisplayCame(unsigned port);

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
   *        `prvsly::KeptLatencyFrames()` of it with the queue
   *        `prvsly::LatencyQueue()` chooses: at least two of the transfers
   *        of the output playing, and with `audio_out=auto` of HDMI's or the
   *        headphone jack's too; at most what the queue holds. It stays
   *        until the next `Open()`, whichever output plays meanwhile.
   * @return The sample rate, `kSampleRate`, where an output plays or the
   *         setting follows the USB sound devices, `auto` and `usb`, which
   *         may play later; `0` otherwise, and the emulator then plays
   *         nothing.
   */
  unsigned Open(const Opening &opening);

  /**
   * @brief The latency kept since `Open()`, which `FreeFrames()` fills to;
   *        core 1.
   * @return Frames at `kSampleRate`; `0` until `Open()` returned the rate.
   */
  [[nodiscard]] unsigned LatencyFrames() const { return m_nLatency; }

  /**
   * @brief How much more the emulator may write now; core 1.
   * @return Frames, to keep the queue at the latency asked for: the latency
   *         less what the driver's queue and the samples waiting for the
   *         output's write job hold, `0` once they hold that much. Without an
   *         output playing, `prvsly::SilentFreeFrames()` of the latency, half
   *         of it, where the emulator's pacing runs on as it does with an
   *         output.
   */
  unsigned FreeFrames();

  /**
   * @brief Queues the emulator's samples as stereo for the output's write job,
   *        and posts it; core 1. Without an output playing they are dropped.
   * @param samples Its samples, interleaved if stereo, at least @p frames
   *        times the channels of them; `nullptr` writes nothing.
   * @param frames How many frames, at most what `FreeFrames()` gave; what
   *        the queue has no room for is dropped, here or by Circle's driver.
   */
  void Write(const std::int16_t *samples, unsigned frames);

  /**
   * @brief Which output plays now, and its name; the admin's status asks
   *        for it (`PiBoardSource::Sound()`), and the Control Board's Sound panel
   *        between the emulator's frames (`prvsly_sound_playing()`).
   *
   * The admin runs on core 0 and reads the output it owns directly. The F12
   * menu uses `m_Handoff` on core 1, so it remains the handoff's only user.
   * Either call copies the state of the output it finds.
   * It never falls inside one of the emulator's uses, since neither yields
   * inside its use. It never waits for core 0, and core 0's switch waits
   * for it only as long as the copy takes.
   *
   * @return The state of the output playing (`Playing::state`); no output
   *         and no name while nothing plays.
   */
  [[nodiscard]] prvsly::SoundState State();

private:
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
  /// The places of an output's waiting samples: the power of two above the
  /// driver's queue's frames as stereo samples, `65536`, so it holds `65535`
  /// samples, more than the `48000` of the most latency kept.
  static constexpr std::size_t kPendingPlaces = std::bit_ceil(std::size_t{kQueue.frames} * kStereo + 1);

  /** @brief An output that plays, which core 0 owns and core 1 fills. */
  struct Playing {
    /** @brief The job that writes this output's waiting samples into its driver's queue. */
    class WriteJob final : public prvsly::Job {
    public:
      /**
       * @brief The job of one output.
       * @param playing The output whose samples it writes; it outlives the job.
       */
      explicit WriteJob(Playing &playing) : m_pPlaying(&playing) {}

      /** @brief Writes every waiting sample out; a worker core. */
      void Run() override;

    private:
      Playing *m_pPlaying;  ///< The output, from the constructor; never null.
    };

    /**
     * @brief An output with the sound whose gain its write job applies.
     * @param owner The sound; it outlives the output.
     */
    explicit Playing(Pi4Sound &owner) : sound(&owner), write_job(*this) {}

    /// Its driver, started; `nullptr` only before it is set.
    std::unique_ptr<CSoundBaseDevice> device{};
    /// Its queue and transfer, which `Open()` keeps the latency by: the
    /// board's DMA queue (`kPi4SoundQueue` or `kPi5SoundQueue`) for HDMI and
    /// the headphone jack, `prvsly::UsbSoundQueue()` for a USB sound device;
    /// empty, `{}`, until it is set.
    prvsly::SoundQueue queue{};
    /// The HDMI port it plays on, for `prvsly::SoundPort::Hdmi`: `0` for
    /// HDMI0, `1` for HDMI1; `0` by default, and for the other outputs.
    /// `FollowDisplay()` watches this port's display.
    unsigned hdmi = 0;
    /// Which output it is and its name (`core/sound/sound_state.hpp`):
    /// the state of the sound while it plays, which `State()` gives. Set
    /// before core 1 can find it, and never changed after; no output and no
    /// name until it is set. `Attach()` follows the USB sound device by its
    /// output, and the log names the output by its name, which is kept
    /// since the USB device is gone by the time the log hears it was
    /// removed.
    prvsly::SoundState state{};
    /// The sound whose gain its write job applies; never null.
    Pi4Sound *sound;
    /// The stereo samples core 1 queued and the write job has not written yet,
    /// `kPendingPlaces` places; empty at the start. Core 1 is its one writer,
    /// and the write job, which never runs on two cores at once, its one reader.
    input::SpscQueue<std::int16_t, kPendingPlaces> pending{};
    /// The job that writes `pending` out; idle at the start.
    WriteJob write_job;
  };

  /**
   * @brief Tries outputs in order, and plays the first that starts in place
   *        of the output playing; core 0.
   *
   * The log hears first the warnings @p order asks for: `"No USB sound
   * device; no sound until one is plugged in"` and `"No headphone jack;
   * sound goes to HDMI"`.
   *
   * @param order The outputs, as `prvsly::SoundOutputOrder()`,
   *        `prvsly::SoundSwitchOrder()`, `prvsly::DisplayGoneOrder()` or
   *        `prvsly::DisplayCameOrder()` gives them.
   * @param usb The USB sound device's output, for `prvsly::SoundPort::Usb`;
   *        `nullptr` without one, and that port doesn't start then.
   * @param hdmi The HDMI port for `prvsly::SoundPort::Hdmi`, `0` or `1`;
   *        `std::nullopt`, the default, for the port with a display on it,
   *        HDMI0 if both or neither have one.
   * @return `true` once one plays; `false` if none does, and the output
   *         playing plays on.
   */
  bool TryOutputs(const prvsly::SoundOrder &order, CUSBAudioStreamingDevice *usb,
                  std::optional<unsigned> hdmi = std::nullopt);

  /**
   * @brief Starts one output; core 0.
   * @param port The output.
   * @param usb The USB sound device's output, for `prvsly::SoundPort::Usb`;
   *        `nullptr` without one, and that port doesn't start then. Tried
   *        or not, it is taken (`TakeUsb()`), so it is not tried again until
   *        it is removed.
   * @param hdmi The HDMI port for `prvsly::SoundPort::Hdmi`, as
   *        `TryOutputs()` takes it.
   * @return The output once it plays; `nullptr` if it doesn't start.
   */
  std::unique_ptr<Playing> StartPort(prvsly::SoundPort port, CUSBAudioStreamingDevice *usb,
                                     std::optional<unsigned> hdmi);

  /**
   * @brief Starts the USB sound device with a new driver of Circle's at
   *        `kSampleRate`, and keeps the queue `prvsly::UsbSoundQueue()`
   *        gives for the transfer the driver then sends; core 0.
   * @param usb The device's output, which Circle's driver plays on: its
   *        product string names it (`prvsly::UsbSoundState()`), `"USB"`
   *        where it has none.
   * @return The output once it plays; `nullptr` if it doesn't start, as on
   *         a device that doesn't list 48000 Hz as a rate of its own.
   */
  std::unique_ptr<Playing> StartUsb(CUSBAudioStreamingDevice &usb);

  /**
   * @brief Starts an output's driver: allocates its queue for
   *        `prvsly::kPiSoundQueueFrames`, has it take signed 16-bit stereo,
   *        and starts it; core 0. Until the emulator writes, the driver sends
   *        silence.
   * @param device The driver.
   * @param state Which output it is and its name, which the log hears.
   * @return The output, with the board's DMA queue, once it plays;
   *         `nullptr` if its queue can't be allocated or it doesn't start,
   *         and the driver is given up then.
   */
  std::unique_ptr<Playing> Start(std::unique_ptr<CSoundBaseDevice> device, const prvsly::SoundState &state);

  /**
   * @brief Queues stereo samples for an output's write job, as many as there
   *        is room for, and drops the rest; core 1.
   * @param playing The output whose queue takes the samples.
   * @param stereo The samples, whole stereo frames, left first.
   */
  void Pend(Playing &playing, std::span<const std::int16_t> stereo);

  /**
   * @brief Applies the gain to an output's waiting samples and writes them
   *        into its driver's queue, `kWriteFrames` at a time, until none
   *        waits; the output's write job, on a worker core.
   *
   * Each piece is taken from the waiting samples only once the driver has it,
   * so `FreeFrames()` counts it as queued all the while. What the driver's
   * queue has no room for is dropped by the driver.
   * @param playing The output whose waiting samples are written.
   */
  void WriteOut(Playing &playing);

  /**
   * @brief Puts an output in place of the one playing; core 0.
   *
   * Core 1 finds @p next from its next call on. The output playing before is
   * stopped and given up once core 1 has left it and its write job is idle.
   * Where core 1 has not left it within `kHandoffWait`, that output is kept,
   * not given up: a stuck use may still hold it. An output that does not stop
   * within `kStopWait` is kept too, since its driver is still running. Kept
   * outputs are destroyed by a later `Play()` once their write jobs and
   * drivers are idle.
   *
   * @param next The output; `nullptr` for none, and nothing plays then.
   */
  void Play(std::unique_ptr<Playing> next);

  /**
   * @brief Takes a USB sound device's output: `Attach()` tries it no more
   *        until it is removed, which `UsbRemovedHandler()` hears; core 0.
   * @param usb The output.
   */
  void TakeUsb(CUSBAudioStreamingDevice &usb);

  /**
   * @brief The USB sound device's output taken is gone; core 0, inside
   *        `UpdatePlugAndPlay()`. The next `Attach()` gives up the output
   *        playing on it, if one does, and looks for another.
   * @param device The output, which is being destroyed and is not touched.
   * @param context The `Pi4Sound`.
   */
  static void UsbRemovedHandler(CDevice *device, void *context);

  /// Circle's interrupt system, from `Initialize()`, for the DMA of the
  /// outputs started later; `nullptr` before it.
  CInterruptSystem *m_pInterrupt = nullptr;
  /// The `audio_out` setting, from `Initialize()`, which core 0 writes
  /// before core 1 starts; `Output::Auto` before it.
  Output m_Choice = Output::Auto;
  /// The output playing, which core 0 owns; `nullptr` at the start and
  /// without one.
  std::unique_ptr<Playing> m_Playing{};
  /// The output playing as core 1 finds it: `m_Playing`, put in by `Play()`;
  /// nothing at the start.
  prvsly::Handoff<Playing> m_Handoff{};
  /// Outputs `Play()` could not give up: core 1 had not left them, or they
  /// were still running. Core 0 only. Empty at the start.
  prvsly::Kept<Playing> m_Kept{};
  /// The USB sound device's output taken, played on or tried; `nullptr` at
  /// the start, without one, and once its removed handler ran. Core 0 at
  /// task level only.
  CUSBAudioStreamingDevice *m_pUsb = nullptr;
  /// Whether HDMI's display has been gone for `kDisplayGoneHold`, after it
  /// was seen there; core 0 only, read by `FollowDisplay()` while HDMI plays.
  HeldSignal m_DisplayGone{kDisplayGoneHold};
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
  /// The work queue the outputs' write jobs go to, from `Initialize()`;
  /// `nullptr` until then, and `Write()` then queues nothing.
  prvsly::Workers *m_pWorkers = nullptr;
};

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_SOUND_SOUND_OUTPUT_HPP_
