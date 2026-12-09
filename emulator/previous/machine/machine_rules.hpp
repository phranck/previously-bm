/**
 * @file machine_rules.hpp
 * @brief What the NeXT's machine works out without Previous: which ROM a
 *        machine starts from and which a file is, when a frame is due, the
 *        display's refresh rate, a path on the card, how fast the NeXT runs,
 *        the cycles a counter ran, the NeXT's speed and its i860's share
 *        between two readings of their counters, and a share in percent.
 *
 * Pure, so `machine_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_RULES_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_RULES_HPP_

#include "core/next/next_choices.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/state.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/**
 * @brief The NeXT ROMs there are, by the machines they start.
 *
 * Each kind's newest ROM found on the card goes into Previous's setting for
 * it where the one named isn't there (`UseRom` in `machine_settings.cpp`),
 * and the kinds index the ROMs found.
 */
enum class RomKind : std::uint8_t {
  /// The NeXT Computer's, ROM 0.8 to 1.2, 64K: `0`, for Previous's
  /// `szRom030FileName`.
  k68030,
  /// The 68040 machines', ROM 2.x, 128K: `1`, for `szRom040FileName`.
  k68040,
  /// The Turbos', ROM 3.x, 128K: `2`, for `szRomTurboFileName`.
  kTurbo,
  /// The NeXTdimension's, 128K: `3`, for its board's `szRomFileName`.
  kDimension,
};

/**
 * @brief The machines a kind of ROM starts, as Choose ROM... says them
 *        beside the ROM, in the approved mockup's words
 *        (`docs/f12-mockup/desk.html`, after `card/roms.txt`).
 * @param kind The kind.
 * @return `"NeXT Computer"` for `RomKind::k68030`, `"NeXTcube, NeXTstation,
 *         NeXTstation Color"` for `RomKind::k68040`, `"Turbos and Color"` for
 *         `RomKind::kTurbo`, and `"NeXTdimension"` for `RomKind::kDimension`;
 *         a string literal each, as `RomStarts()` has it.
 */
[[nodiscard]] std::string_view RomMachines(RomKind kind);

/**
 * @brief Whether a kind of ROM starts a machine, as `card/roms.txt` says:
 *        Choose ROM... lists only the ROMs that start the machine chosen.
 * @param kind The kind.
 * @param machine The machine.
 * @return For the NeXT Computer `RomKind::k68030` alone; for a Turbo
 *         `RomKind::kTurbo` alone; for the NeXTstation Color both
 *         `RomKind::k68040` and `RomKind::kTurbo`; for the NeXTcube and the
 *         NeXTstation `RomKind::k68040` alone. `RomKind::kDimension` starts
 *         no CPU board. `false` for every other pair.
 */
[[nodiscard]] bool RomStarts(RomKind kind, const next::Machine &machine);

/**
 * @brief The kind of ROM a machine starts from, as Previous's `rom.c` loads
 *        it by the machine's type.
 * @param machine The machine.
 * @return `RomKind::k68030` for the NeXT Computer, `RomKind::kTurbo` for a
 *         Turbo, `RomKind::k68040` for the other 68040 machines.
 */
[[nodiscard]] RomKind RomKindOf(const next::Machine &machine);

/**
 * @brief Which ROM a file is: 64K for the 68030, 128K for the others, the
 *        Turbos' told by `"3."` or `"3_"` or `v74` in its name (Previous's
 *        own are `Rev_2.5_v66.BIN` and `Rev_3.3_v74.BIN`). A 128K file whose
 *        name starts `ND_` in any letter case is the NeXTdimension's.
 *
 * For every other 128K file the first `2` or `3` followed by `.` or `_` decides:
 * `3` is a Turbo's, `2` a 68040's. Without one, `v74` in any case makes it
 * a Turbo's, and anything else a 68040's.
 *
 * @param name The file's name.
 * @param bytes Its size: `65536` for the 68030, `131072` for the others.
 * @return The kind, or `std::nullopt` for a file of another size.
 */
[[nodiscard]] std::optional<RomKind> KindOfRom(std::string_view name, std::uint64_t bytes);

/// The ROM Previous misses as it asks for one (`DlgMissing_Rom` in `dialog_calls.cpp`).
struct MissingRom {
  /// The machine as Previous names it, such as `"NeXTstation "`, whose blanks around it are left out; empty by default.
  std::string_view machine;
  /// The ROM's path the setting names; empty for none, the default.
  std::string_view path;
};

/**
 * @brief Why Previous stops without the ROM a machine starts from, as the
 *        screen and the log say it (`DlgMissing_Rom` in `dialog_calls.cpp`).
 *
 * Without a path the card holds no ROM of the machine's kind, as the setting
 * stays empty then (`UseRom()` in `rom_settings.cpp`): "The card holds no ROM
 * for the NeXTstation." With one, the ROM set is gone: "The NeXTstation's ROM
 * /roms/Rev_2.5_v66.BIN is not on the card."
 *
 * @param missing The machine and the ROM's path.
 * @param out Where the sentence goes, after what it holds.
 */
void MissingRomReason(const MissingRom &missing, TextLine &out);

/**
 * @brief Whether a ROM's path comes after another's, in any case: of two of
 *        a kind, the later name is the newer ROM (`Rev_1.2` after
 *        `Rev_1.0`), which the ROM search keeps.
 * @param path The path.
 * @param other The other path.
 * @return `true` if @p path comes after @p other, `false` if not, and for
 *         two the same.
 */
[[nodiscard]] bool LaterRomName(std::string_view path, std::string_view other);

/**
 * @brief A path on the card: the root, the folder and the name, with a `/`
 *        between them where none is.
 * @param root The root, the `root` setting; one ending in `/` gets no
 *        other.
 * @param folder The folder in it; `""` for the root.
 * @param name The name; `""` for the folder, which then ends in `/`.
 * @param out Where the path and a NUL go.
 * @return The path's length, or `0` if it doesn't fit, and then nothing is
 *         written.
 */
std::size_t CardPath(std::string_view root, std::string_view folder, std::string_view name, std::span<char> out);

/**
 * @brief When the NeXT's display is next shown, once each display refresh.
 *
 * The front end keeps one (`Front::frames` in `front_end.cpp`): it starts
 * it as the emulator starts and after the menu, and shows a frame on a
 * turn where one is due. Where the display counts its refreshes
 * (`prvsly_picture_refresh_count()`), a frame is due once the count has
 * moved since the last frame, so each refresh gets one frame and the frames
 * keep the display's own phase. Elsewhere a frame is due a refresh on the
 * clock after the last one.
 */
class FramePacer {
public:
  /// A frame further off than this from when it was due on the clock is
  /// due from now: `0.25` seconds, after the menu was open, or the NeXT was
  /// paused. A shorter time starts over after smaller hitches, a longer one
  /// lets frames catch up longer.
  static constexpr double kResyncSeconds = 0.25;

  /**
   * @brief Starts from now: a frame is due at once.
   * @param now The time, in seconds (`prvsly_time()`).
   */
  void Start(double now) {
    m_fNext = now;
    m_oShownAt.reset();
  }

  /**
   * @brief Whether a frame is due.
   * @param now The time, in seconds.
   * @param refresh The display's count of its refreshes now, or
   *        `std::nullopt` where the display has none.
   * @return With a count, `true` once it differs from the count the last
   *         frame was shown at, or no frame was shown since the start. A
   *         count that wraps (at `63` on the HVS) moves on all the same; one
   *         that comes round to the same value in the meantime holds the
   *         frame at most one refresh longer. Without a count, `true` once
   *         the clock reached a refresh after the last frame. `false`
   *         otherwise.
   */
  [[nodiscard]] bool Due(double now, std::optional<unsigned> refresh) const {
    if (refresh) {
      return !m_oShownAt || *refresh != *m_oShownAt;
    }
    return now >= m_fNext;
  }

  /**
   * @brief A frame was shown: the next is due once the display's count
   *        moves, and on the clock a refresh later, or a refresh from now
   *        where it was more than `kResyncSeconds` off.
   *
   * The clock is kept going with a count too, so a display whose count goes
   * away (the kernel's display driver falling back to the firmware's
   * framebuffer) is paced on from the last frame.
   *
   * @param now The time, in seconds.
   * @param rate The display's refresh rate, in Hz, above `0`: the measured
   *        one (`prvsly_next_refresh_rate()`).
   * @param refresh The display's count of its refreshes as the frame was
   *        shown, or `std::nullopt` where the display has none.
   */
  void Shown(double now, double rate, std::optional<unsigned> refresh);

private:
  /// When the next frame is due on the clock, in seconds; `0` at the start.
  double m_fNext = 0.0;
  /// The display's count of its refreshes as the last frame was shown;
  /// empty at the start and where the display has no count.
  std::optional<unsigned> m_oShownAt;
};

/**
 * @brief Whether a measured refresh rate is a display's: between 20 and
 *        250 Hz.
 *
 * The front end keeps a measure only where it is (`MeasureRefreshRate` in
 * `front_end.cpp`).
 *
 * @param rate The rate, in Hz.
 * @return `true` above `20` and below `250`, `false` otherwise.
 */
[[nodiscard]] bool PlausibleRefreshRate(double rate);

/**
 * @brief A display's refresh rate from the times of its refreshes: the
 *        median of the gaps from one to the next, which a missed refresh,
 *        one gap twice as long, doesn't move.
 *
 * The front end measures it over 20 refreshes (`kMeasuredRefreshes` in
 * `front_end.cpp`).
 *
 * @param times The times of refreshes one after the other, in seconds.
 * @return The rate in Hz, one over the median gap, the upper of the two
 *         middle ones for an even count; `0` for fewer than two times, or no
 *         time between them.
 */
[[nodiscard]] double RefreshRate(std::span<const double> times);

/**
 * @brief How fast a clock's cycles ran, as a share of that clock's speed.
 *
 * The emulator measures the NeXT's speed with it about every 2 s of the
 * NeXT's time (`kSpeedEvents` and `Main_EventHandler` in
 * `previous_run.cpp`), and `SharesBetween()` both the NeXT's and its i860's
 * between two readings of their counters.
 *
 * @param cycles The CPU's cycles in the time.
 * @param megahertz The clock they are measured against: the real machine's,
 *        Previous's `nCpuFreq`, for the m68k, and `i860_cpu_device::kMegahertz`
 *        for the i860; `0` or less gives `1`.
 * @param microseconds The time; `0` gives `1`.
 * @return The share: `1` for the clock's speed, below it slower, above it
 *         faster; `1` for no time.
 */
[[nodiscard]] double SpeedFactor(std::uint64_t cycles, double megahertz, std::uint64_t microseconds);

/**
 * @brief The cycles a counter ran from one reading to the next.
 *
 * `SharesBetween()` measures the NeXT's m68k and its NeXTdimension's i860
 * with it. The m68k's counter starts again from `0` at each start of the
 * NeXT, and the i860's with a new board, which a reading below the one
 * before tells.
 *
 * @param now The counter's reading now.
 * @param before Its reading before; `0` before the first.
 * @return @p now less @p before, and all of @p now where it is below
 *         @p before.
 */
[[nodiscard]] std::uint64_t CyclesSince(std::uint64_t now, std::uint64_t before);

/** @brief How fast the NeXT ran, and how much of its clock a NeXTdimension's
 *         i860 kept, between two readings of their counters. */
struct SpeedShares {
  /// The NeXT's speed, as a share of the real machine's (`SpeedFactor()` of
  /// the m68k's cycles): `1` for its speed, below it slower, above it
  /// faster; `1` by default.
  double next = 1.0;
  /// The share of its clock the i860 ran or rested (`SpeedFactor()` of its
  /// cycles): `1` for all of it; none where the later reading has no active
  /// board, the default.
  std::optional<double> i860;
};

/**
 * @brief How fast the NeXT ran, and how much of its clock a NeXTdimension's
 *        i860 kept, between two readings of their counters.
 *
 * The log's speed line reports them every 10 s (`ReportSpeed` in
 * `front_end.cpp`), from the reading of its last report to the reading of
 * this one. `tests/pi/checks.py` works out the same from two readings of
 * the admin's structured state (`shares_between()` there), in Python, as it
 * reads them over the network; the two are kept the same by hand, and their
 * tests use the same figures (`TestShares` in `machine_test.cpp` and
 * `SharesTest` in `tests/pi/checks_test.py`). There, a counter or a time
 * that went back, after the NeXT or the Pi started again, refuses the
 * measure rather than counting all the counter reads.
 *
 * @param before The earlier reading.
 * @param after The later reading.
 * @return Each counter's cycles from @p before to @p after (`CyclesSince()`,
 *         so a counter that started again counts all it reads), against its
 *         clock in @p after over the microseconds between the two readings,
 *         `0` where @p after is not later, which `SpeedFactor()` takes as
 *         the clock's own speed. The i860's share is there where @p after has
 *         an active board; a @p before without one counts it from `0`.
 */
[[nodiscard]] SpeedShares SharesBetween(const machine::SpeedReading &before, const machine::SpeedReading &after);

/**
 * @brief A share in whole percent, rounded to the nearest, halves away from
 *        `0`.
 *
 * The NeXT's speed (`prvsly_next_speed_percent()`), and the NeXT's speed,
 * the i860's share and the profile's shares in the log's report, are written
 * so.
 *
 * @param share The share: `1` for all of it.
 * @return The percent, `100` for all of it.
 */
[[nodiscard]] int Percent(double share);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_MACHINE_RULES_HPP_
