/**
 * @file hdmi_sound_device.hpp
 * @brief HDMI sound on either HDMI port of the Pi 4 or 5.
 *
 * Circle's `CHDMISoundBaseDevice` drives HDMI0 only ("This driver does not
 * support HDMI1 on Raspberry Pi 4"); this is that driver, adapted to take
 * the port, for the Pi 4 and 5 only and with DMA only. The port's
 * registers, and how InfoFrames and the audio clock regeneration are
 * written, are the direct display driver's (`boards/raspberry-pi/display/`).
 *
 * Derived from Circle, `lib/sound/hdmisoundbasedevice.cpp` and
 * `include/circle/sound/hdmisoundbasedevice.h`, Copyright (C) 2021-2024
 * R. Stange <rsta2@o2online.de>, GPL 3 or later: the register set-up, the
 * MAI, the audio InfoFrame, N and CTS, the DMA; for the Pi 5, its core
 * register offsets, the D0 stepping's DMA request and MAI threshold
 * fields, and no PHY power control. Changed here: the registers are those
 * of the port asked for; the MAI sample rate ratio is worked out by
 * `core/numbers/fraction.hpp`; HDMI1's 108 MHz audio clock is ungated; CTS
 * is rounded, as the mode setter rounds it.
 *
 * HDMI1's addresses (the port tables in
 * `boards/raspberry-pi/display/pi4/regs.hpp` and
 * `boards/raspberry-pi/display/pi5/regs.hpp`):
 *  - BCM2711 device tree (arch/arm/boot/dts/broadcom/bcm2711.dtsi, node
 *    hdmi1): core at 0x7EF05700, PHY at 0x7EF05F00, packet RAM at
 *    0x7EF06B00, the shared "hd" block at 0x7EF20000; DMA request 17
 *    (HDMI0's is 10).
 *  - BCM2712 device trees (Raspberry Pi Linux, arch/arm64/boot/dts/
 *    broadcom/bcm2712.dtsi, bcm2712-rpi.dtsi, bcm2712d0-rpi-5-b.dts):
 *    HDMI0's core at 0x7C701400, PHY 0x7C701D00, packet RAM 0x7C703800;
 *    HDMI1's at 0x7C706400, 0x7C706D00, 0x7C708800; "hd" at 0x7C720000;
 *    the DVP at 0x7C700000; DMA requests 10 and 17, 12 and 13 on D0.
 *  - Linux, drivers/gpu/drm/vc4/vc4_hdmi_regs.h (vc5_hdmi_hdmi1_fields,
 *    vc6_hdmi_hdmi0_fields, vc6_hdmi_hdmi1_fields): HDMI1's MAI
 *    registers at 0x30 to 0x40 in "hd" (HDMI0's at 0x10 to 0x20); its
 *    core registers at the same offsets as HDMI0's; on the Pi 5 the hot
 *    plug register at 0x1C8.
 *  - Linux, drivers/clk/bcm/clk-bcm2711-dvp.c: bit 4 of the DVP's
 *    MISC_CONFIG (DVP + 8) gates HDMI1's 108 MHz audio clock (set = off);
 *    the Pi 5's DVP is the same block ("brcm,brcm2711-dvp").
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_SOUND_HDMI_SOUND_DEVICE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_SOUND_HDMI_SOUND_DEVICE_HPP_

#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/display/hdmi.hpp"
#include "core/memory/heap_array.hpp"

#include <array>
#include <atomic>
#include <circle/dmachannel.h>
#include <circle/interrupt.h>
#include <circle/spinlock.h>
#include <cstdint>
#include <memory>
#include <optional>

/** @brief The sound's rate and how much the DMA moves at a time. */
struct HdmiSoundFormat {
  /// Samples a second: `Pi4Sound` passes `48000`; `0` by default. The MAI's
  /// format names it if it is one of `8000` to `192000` it lists, the
  /// sample rate ratio is the 108 MHz audio clock over it, and N and CTS
  /// are worked out for it.
  unsigned sample_rate = 0;
  /// As for `CHDMISoundBaseDevice`: twice the frames per DMA buffer, a
  /// multiple of 384; `0` by default. `Pi4Sound` passes `768` on the Pi 4
  /// and `3072` on the Pi 5. Each of the two DMA buffers holds this many
  /// 32-bit words, and the DMA fills one from the queue at a time.
  unsigned chunk_size = 0;
};

/** @brief A DMA buffer the DMA has played. */
struct DmaDone {
  unsigned buffer = 0;           ///< The buffer, `0` or `1`; `0` by default.
  /// `false`, the default, if the DMA failed, and the sound then stops for
  /// good; `true` if the buffer was played.
  bool ok = false;
};

/**
 * @brief HDMI sound on one of the Pi 4's or 5's HDMI ports.
 *
 * `Pi4Sound` makes one for the port with a display on it and starts it on
 * core 0 (`boards/raspberry-pi/sound/sound_output.cpp`).
 */
class Pi4HdmiSound : public CSoundBaseDevice {
public:
  /**
   * @brief Sound on a port, in IEC 958 frames, with its two DMA buffers
   *        allocated; nothing is written to the port yet.
   * @param interrupt Circle's interrupt system, for the DMA.
   * @param port `0` for HDMI0, anything else for HDMI1.
   * @param format The sample rate and the DMA's chunk size.
   */
  Pi4HdmiSound(CInterruptSystem *interrupt, unsigned port, const HdmiSoundFormat &format);
  /** @brief Stops the audio InfoFrame and resets the MAI. */
  ~Pi4HdmiSound() override;
  Pi4HdmiSound(const Pi4HdmiSound &) = delete;
  Pi4HdmiSound &operator=(const Pi4HdmiSound &) = delete;
  Pi4HdmiSound(Pi4HdmiSound &&) = delete;
  Pi4HdmiSound &operator=(Pi4HdmiSound &&) = delete;

  /**
   * @brief Starts playing: the first time it also sets the MAI, the audio
   *        packet, the clock and the audio InfoFrame up, and ungates
   *        HDMI1's audio clock.
   * @return `TRUE` once the DMA plays silence and then the queue; `FALSE` if
   *         a DMA buffer is missing, the display takes no sound (logged as
   *         `"HDMI0: the display takes no sound"` or HDMI1's), the pixel
   *         clock is unknown, or it is already running.
   */
  boolean Start() override;

  /** @brief Stops playing, if it plays: the DMA and the MAI stop. */
  void Cancel() override;

  /**
   * @brief Whether it plays.
   * @return `TRUE` while running or being cancelled; `FALSE` before
   *         `Start()`, after it stopped, and once it failed.
   */
  boolean IsActive() const override;

  /**
   * @brief The port a display is plugged into.
   * @return `0` for HDMI0, also if both are, `1` for HDMI1, or
   *         `std::nullopt` if neither is, and `Pi4Sound` then takes HDMI0.
   */
  static std::optional<unsigned> ConnectedPort();

  /**
   * @brief Whether a display is plugged into a port, as its hot plug line
   *        says; any core, a read of one register.
   * @param port `0` for HDMI0, `1` for HDMI1; no other.
   * @return `true` while a display is plugged in and switched on; `false`
   *         without one.
   */
  static bool DisplayOn(unsigned port);

private:
  /** @brief Where the device is. */
  enum class State {
    /// Not yet started; the start. The first `Start()` sets the port up.
    Created,
    /// Set up, not playing: after `Cancel()`. `Start()` plays again without
    /// setting up.
    Idle,
    /// Playing; `IsActive()` is `TRUE`.
    Running,
    /// Being stopped by `Cancel()`; `IsActive()` is still `TRUE`.
    Cancelled,
    /// It can't play: no DMA buffer, no sound on the display, no pixel
    /// clock, or a failed DMA. `Start()` refuses from here on.
    Error,
  };

  /**
   * @brief Sets the MAI, the audio packet and the clock up, once: the MAI's
   *        sample rate ratio and format, its thresholds for the SoC, two
   *        channels, the audio packet, N and CTS for the pixel clock, and the
   *        audio InfoFrame, whose failure is logged.
   */
  void RunHdmi();

  /** @brief Stops the MAI and powers the PHY's sound part down. */
  void StopHdmi();

  /**
   * @brief Stops the audio InfoFrame, logging a failure, and resets the
   *        MAI.
   */
  void ResetHdmi();

  /**
   * @brief Switches the PHY's random generator for sound on or off, where
   *        the board has that control: the Pi 4 has it, the Pi 5 hasn't
   *        (`kms::hdmi::SoundPhyPowerdown`).
   * @param on `true` while sound plays, `false` to power it down.
   */
  void PowerPhy(bool on);

  /**
   * @brief A DMA buffer has been played: fills it again from the queue.
   *
   * Does nothing unless it plays. A failed DMA stops the sound for good
   * (`State::Error`). Circle's `GetChunk()` fills what the queue lacks with
   * silence and always gives a whole chunk (`lib/sound/soundbasedevice.cpp`),
   * so the sound plays on until `Cancel()`.
   *
   * @param done The buffer, and whether the DMA failed.
   */
  void DmaCompletion(const DmaDone &done);

  /**
   * @brief The DMA channel's completion routine.
   * @param channel The DMA channel, left aside.
   * @param buffer The buffer played, `0` or `1`.
   * @param ok `FALSE` if the DMA failed.
   * @param param This device.
   */
  static void DmaCompletionStub(unsigned channel, unsigned buffer, boolean ok, void *param);

  unsigned m_nPort;                       ///< `0` for HDMI0, `1` for HDMI1.
  kms::PortWiring m_Wiring;               ///< The port's registers (`kms::Ports`).
  HdmiSoundFormat m_Format;               ///< Sample rate and chunk size, as given.
  /// The pixel clock CTS is worked out for, in Hz: Circle's BVB pixel clock,
  /// read by the first `Start()`; `0` before, and a `0` read stops the
  /// start.
  unsigned long m_ulPixelClockRate = 0;
  /// Where the device is; `State::Created` at the start. Read by
  /// `IsActive()` from any core, written under the spin lock.
  std::atomic<State> m_State{State::Created};
  /// The DMA channel feeding the MAI, a lite channel; it plays the two
  /// buffers in turn on the port's DMA request.
  std::unique_ptr<CDMAChannel> m_DmaChannel;
  /// The two buffers it plays in turn, `chunk_size` words each; empty if
  /// their memory is missing, and `Start()` then fails.
  std::array<prvsly::HeapArray<std::uint32_t>, 2> m_DmaBuffers;
  /// Between the DMA's completion and `Cancel()`.
  CSpinLock m_SpinLock;
};

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_SOUND_HDMI_SOUND_DEVICE_HPP_
