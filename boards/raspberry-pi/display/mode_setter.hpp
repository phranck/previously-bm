/**
 * @file mode_setter.hpp
 * @brief Re-timing an HDMI port to another mode, as both boards do it.
 *
 * Through its pixel valve, the HDMI encoder and its PHY, with the HVS
 * channel restarted to match. It switches between the CTA modes the
 * kernel knows and the display's own detailed timings (`video_modes.hpp`).
 * The firmware's mode it starts from has to be one of the CTA modes. A mode
 * the PHY or the pixel valve can't run is refused, and if a step doesn't
 * complete, the old mode is put back. Each board's mode setter adds its own
 * steps: its port table, its PHY, and what its pixel valve needs besides
 * the timings. `DisplayCore::MatchRate` drives it (`display_core.hpp`).
 *
 * The steps and their order follow the behaviour of the Linux vc4 display
 * driver.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MODE_SETTER_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MODE_SETTER_HPP_

#include "boards/raspberry-pi/display/firmware.hpp"
#include "boards/raspberry-pi/display/hdmi.hpp"
#include "core/hdmi/video_modes.hpp"
#include "core/picture/picture.hpp"
#include "boards/raspberry-pi/display/register_address.hpp"
#include "core/text/text_line.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>

namespace kms {

/** @brief What a mode setter needs of the HVS channel feeding its port. */
class ScanoutChannel {
public:
  /** @brief Stops the channel, before the port's mode changes. */
  virtual void StopChannel() = 0;

  /**
   * @brief Starts the channel again, for the new mode.
   * @param size The new mode's size.
   */
  virtual void StartChannel(const Size &size) = 0;

  ScanoutChannel(const ScanoutChannel &) = delete;
  ScanoutChannel &operator=(const ScanoutChannel &) = delete;
  ScanoutChannel(ScanoutChannel &&) = delete;
  ScanoutChannel &operator=(ScanoutChannel &&) = delete;

protected:
  ScanoutChannel() = default;
  ~ScanoutChannel() = default;
};

/**
 * @brief Logs that the display lists no mode of a size at a frame rate:
 *        `"No "`, the size, `" mode at "`, the rate to two places,
 *        `" Hz the display lists; keeping "` and @p kept.
 * @param size The size asked for.
 * @param fps The frames a second asked for.
 * @param kept What runs on instead, the line's end.
 */
void LogNoListedMode(const Size &size, double fps, const prvsly::TextLine &kept);

/**
 * @brief Logs that the display names no preferred mode, for `resolution`
 *        `auto`: `"The display names no preferred mode; keeping "` and
 *        @p kept.
 * @param kept What runs on instead, the line's end.
 */
void LogNoPreferredMode(const prvsly::TextLine &kept);

/**
 * @brief Logs that the port can't run a mode the setting asks for:
 *        `"This HDMI port can't run "`, the mode, `"; keeping "` and @p kept.
 * @param mode The mode.
 * @param kept What runs on instead, the line's end.
 */
void LogCannotRun(const Timing &mode, const prvsly::TextLine &kept);

/** @brief Switches one HDMI port between video modes. */
class HdmiModeSetter {
public:
  HdmiModeSetter(const HdmiModeSetter &) = delete;
  HdmiModeSetter &operator=(const HdmiModeSetter &) = delete;
  HdmiModeSetter(HdmiModeSetter &&) = delete;
  HdmiModeSetter &operator=(HdmiModeSetter &&) = delete;

  /**
   * @brief Works on a port from now on, as the board's port table wires it.
   *
   * `DisplayCore::Attach` sets the port the HVS channel feeds.
   *
   * @param port `0` for HDMI0, anything else for HDMI1.
   */
  void SetPort(unsigned port);

  /**
   * @brief The mode the port is running.
   *
   * The first look at the firmware's pixel valve logs its pixels a clock
   * (`NoteFirmwarePixelValve()`); a firmware mode the kernel doesn't know is
   * logged with its sizes and totals.
   *
   * @return The mode last set here, or else the firmware's with its nominal
   *         pixel clock; `std::nullopt` if the pixel valve isn't running, or
   *         runs a mode that isn't a CTA mode the kernel knows, which
   *         `Set()` then refuses and `DisplayCore::MatchRate` starts the
   *         port anew with `Start()`.
   */
  std::optional<Timing> Current();

  /**
   * @brief Whether the port can run a mode.
   *
   * Known once Current() has looked at the firmware's pixel valve, which
   * says how many pixels a clock it takes.
   *
   * @param timing The mode.
   * @return `true` if the PHY runs its pixel clock and the pixel valve its
   *         horizontal timings at the board's pixels a clock; `false`
   *         otherwise, and the mode isn't set.
   */
  [[nodiscard]] bool CanRun(const Timing &timing) const;

  /**
   * @brief The display's EDID on the port, read once and logged.
   *
   * Over DDC first where the board reads it (`ReadEdidOverDdc()`), since
   * the firmware reads a display's EDID only as it starts and a display
   * plugged in later may be another; taken if it is valid. Otherwise through
   * the firmware, for HDMI0 with the older tag too if the newer one gives
   * nothing usable. Each read is logged.
   *
   * @return What the display says it takes: its modes, which the resolution
   *         is chosen from, and whether it is an HDMI sink, which decides
   *         HDMI or DVI and the colour range.
   */
  const Edid &GetEdid();

  /**
   * @brief Switches to a mode, and logs `"Video mode "` and the mode, or
   *        `"Setting the video mode failed; going back"`.
   * @param channel The HVS channel feeding the port.
   * @param timing The mode.
   * @param audio_sample_rate The HDMI sound's samples a second, for its
   *        clock: `48000` from the kernel; `0` for none.
   * @param reinstall Called between stopping and restarting the channel,
   *        to put the picture's display list back.
   * @return `false` if no mode is known to run or the port can't run the
   *         mode (nothing changes), or if it failed; the old mode is then put
   *         back if it can be. `true` once the mode runs.
   */
  bool Set(ScanoutChannel &channel, const Timing &timing, unsigned audio_sample_rate,
           const std::function<void()> &reinstall);

  /**
   * @brief Starts a port nothing runs, and logs `"Video mode "` and the mode,
   *        or `"Starting the video mode failed"`.
   *
   * For a port the firmware didn't start, which `Set()` refuses since no
   * mode runs to go back to (`DisplayCore::Attach` in `display_core.hpp`).
   *
   * @param channel The HVS channel feeding the port.
   * @param timing The mode.
   * @param audio_sample_rate As for `Set()`.
   * @param reinstall As for `Set()`.
   * @return `false` if the port can't run the mode (nothing changes) or it
   *         failed; `true` once the mode runs.
   */
  bool Start(ScanoutChannel &channel, const Timing &timing, unsigned audio_sample_rate,
             const std::function<void()> &reinstall);

  /**
   * @brief Runs the current mode's size at a frame rate.
   *
   * Switches to the mode of @p current's size that runs at the frame rate
   * asked for, if the display lists one; otherwise sets the sound's clock
   * for the mode as it is.
   *
   * @param channel The HVS channel feeding the port.
   * @param current The mode running.
   * @param request The frame rate and the sound's sample rate.
   * @param reinstall As for `Set()`.
   * @return `true` once a mode of its size at the rate was asked for,
   *         whether it ran, was undone or was refused; `false` if the mode
   *         stayed, as when the display lists no mode of its size at the
   *         rate, which is logged, or the running mode is the one wanted.
   */
  bool KeepSizeMatchRate(ScanoutChannel &channel, const Timing &current, const ModeRequest &request,
                         const std::function<void()> &reinstall);

  /**
   * @brief Sets HDMI sound's clock regeneration for a mode's pixel clock, and
   *        logs `"HDMI sound: CTS "` with the new and the old CTS when it
   *        changed.
   *
   * `Set()` does it for a new mode; this is for the mode the firmware set,
   * where the sound's own guess at the pixel clock may be wrong.
   *
   * @param timing The mode.
   * @param audio_sample_rate The sound's samples a second; `0` writes
   *        nothing.
   */
  void SetAudioClock(const Timing &timing, unsigned audio_sample_rate);

protected:
  /** @brief How video is stopped: each board's `StopVideoBits()` gives it. */
  struct VideoStop {
    /// `VID_CTL`'s bits set at once, before 1 ms passes; `0` by default.
    std::uint32_t set = 0;
    /// Its bits cleared after that 1 ms (`kBlankSettle`); `0`, none, by
    /// default.
    std::uint32_t clear_after = 0;
  };

  HdmiModeSetter() = default;
  ~HdmiModeSetter() = default;

  /**
   * @brief How the port worked on is wired.
   * @return Its registers, from the board's port table.
   */
  [[nodiscard]] const PortWiring &Wiring() const { return m_Wiring; }

  /**
   * @brief Which port is worked on.
   * @return `0` for HDMI0, `1` for HDMI1.
   */
  [[nodiscard]] unsigned PortNumber() const { return m_nPort; }

  /**
   * @brief The board's port table.
   * @param port `0` for HDMI0, `1` for HDMI1.
   * @return How the port is wired.
   */
  [[nodiscard]] virtual const PortWiring &BoardPort(unsigned port) const = 0;

  /**
   * @brief The pixels a clock the firmware's pixel valve may run at.
   * @return The choices, tried in turn until the timings read back name a
   *         known mode.
   */
  [[nodiscard]] virtual std::span<const unsigned> PixelsPerClockTried() const = 0;

  /**
   * @brief Called once, with what the firmware's pixel valve runs at; logs
   *        `"Pixel valve at "` and the pixels and `" pixel(s) a clock"`
   *        unless the board does more.
   * @param pixels_per_clock Its pixels a clock: `1` or `2`.
   */
  virtual void NoteFirmwarePixelValve(unsigned pixels_per_clock);

  /**
   * @brief The pixels a clock a new mode's pixel valve runs at.
   * @return `1` or `2`; the horizontal timings are divided by it.
   */
  [[nodiscard]] virtual unsigned PixelsPerClock() const = 0;

  /**
   * @brief The pixel valve's FIFO level.
   * @return The level for `CONTROL`'s FIFO level fields, up to `255`.
   */
  [[nodiscard]] virtual unsigned FifoLevel() const = 0;

  /**
   * @brief `V_CONTROL`'s bits besides "continuous".
   * @return The bits; `0`, none, unless the board needs some.
   */
  [[nodiscard]] virtual std::uint32_t VControlExtra() const;

  /**
   * @brief Writes what the pixel valve needs besides its timings, mux and
   *        control; nothing unless the board needs it.
   */
  virtual void WritePixelValveExtras();

  /**
   * @brief Whether the PHY can run a TMDS rate.
   * @param tmds_hz The TMDS character rate, in Hz.
   * @return `true` if it can, `false` if not, and `CanRun()` then refuses
   *         the mode.
   */
  [[nodiscard]] virtual bool PhyCanRun(std::uint64_t tmds_hz) const = 0;

  /**
   * @brief Sets the PHY up for a TMDS rate.
   * @param tmds_hz The TMDS character rate, in Hz, which `PhyCanRun()` has
   *        accepted.
   */
  virtual void SetPhy(std::uint64_t tmds_hz) = 0;

  /** @brief Powers the PHY down, as a mode change stops video. */
  virtual void PowerDownPhy() = 0;

  /**
   * @brief How the board stops video.
   * @return `VID_CTL`'s bits set and cleared.
   */
  [[nodiscard]] virtual VideoStop StopVideoBits() const = 0;

  /**
   * @brief Reads the display's EDID over the port's DDC bus, without the
   *        firmware; `GetEdid()` asks before it asks the firmware.
   * @return The EDID read; `std::nullopt`, unless the board reads DDC
   *         itself.
   */
  [[nodiscard]] virtual std::optional<DisplayEdid> ReadEdidOverDdc();

private:
  /**
   * @brief Takes the port through the steps to a mode: stops it, starts
   *        the channel at the new size, raises HDMI's clocks, sets the PHY,
   *        the timings, the pixel valve, the colour conversion and the FIFO,
   *        starts video, HDMI or DVI, recentres the FIFO, and sets the
   *        sound's clock.
   * @param channel The HVS channel feeding the port.
   * @param timing The mode.
   * @param audio_sample_rate As for `Set()`.
   * @param reinstall As for `Set()`.
   * @return `false` if a step doesn't complete: HDMI or DVI mode, the AVI
   *         InfoFrame, or the FIFO's recentring; `true` otherwise.
   */
  bool Apply(ScanoutChannel &channel, const Timing &timing, unsigned audio_sample_rate,
             const std::function<void()> &reinstall);

  /**
   * @brief Stops video, the pixel valve and the channel, and powers the PHY
   *        down.
   *
   * Saves the packets being sent, stops the pixel valve's video, waits up
   * to 1 ms for it and 20 ms for the FIFO to drain, stops the packets and
   * video as the board says, and blanks the picture.
   *
   * @param channel The HVS channel feeding the port.
   */
  void Disable(ScanoutChannel &channel);

  /**
   * @brief Sets the pixel valve up for a mode and enables it: its timings,
   *        continuous frames, no channel swap, the board's extras, and
   *        `CONTROL` with the FIFO's level, 24-bit RGB and the HDMI clock.
   * @param timing The mode.
   */
  void SetPixelValve(const Timing &timing);

  PortWiring m_Wiring;                   ///< The port worked on, from `SetPort()`.
  unsigned m_nPort = 0;                  ///< Its number, `0` or `1`; `0` at the start.
  /// `RAM_PACKET_CONFIG` before disabling, which `StartHdmiOrDvi()` sends
  /// again; `0` at the start.
  std::uint32_t m_nSavedPackets = 0;
  std::optional<DisplayEdid> m_Edid;     ///< The display's EDID, once read; none at the start.
  /// The mode last set here; none while the firmware's runs, and
  /// `Current()` then reads the pixel valve.
  std::optional<Timing> m_Set;
  /// Whether the firmware's pixel valve was looked at, so its pixels a
  /// clock are logged once; `false` at the start.
  bool m_bPvRead = false;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MODE_SETTER_HPP_
