/**
 * @file script_line.hpp
 * @brief A line of the desktop simulator's script: the frame it runs at, its
 *        command and the command's argument.
 *
 * A script on the simulator's standard input drives a test, one command a
 * line, each after the display refresh it runs at:
 *
 * @verbatim
 *   <frame> key <usage> <0|1>          a key pressed or let go (USB HID usage)
 *   <frame> type <text>                text typed, a key at a time ("\n" is Return)
 *   <frame> mouse <dx> <dy> <buttons>  the mouse moved (buttons: bit 0 left)
 *   <frame> shot <file.ppm>            a screenshot of what is shown
 *   <frame> audio                      the sound output's statistics, to the log
 *   <frame> webui <reboot|reboot-at-once|coldstart>   a request from the admin
 *   <frame> run <path>                 the NeXT started from a disk image
 *   <frame> f12 <close|restart-next|restart-previously|power-off>
 *                                      the Control Board closed with another machine chosen
 *   <frame> quit                       the end of the test
 * @endverbatim
 *
 * A line that is empty, starts with `'#'`, or has no frame or a command not
 * listed is left out. The simulator reads a line once the one before has run,
 * and runs it at the first refresh at or after its frame
 * (`Simulator::RunScript` in `boards/desktop/simulator/simulator.cpp`), so
 * lines run in their order, and one whose frame has passed runs at once.
 * Pure computation on text, so `script_line_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_SCRIPT_SCRIPT_LINE_HPP_
#define PRVSLY_BOARDS_DESKTOP_SCRIPT_SCRIPT_LINE_HPP_

#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::desktop {

/**
 * @brief What a script's line does, as `Simulator::Run` in
 *        `boards/desktop/simulator/simulator.cpp` carries it out.
 */
enum class ScriptCommand : std::uint8_t {
  /// `key`: a key pressed or let go (`ReadKeyArgument()`). A usage from
  /// `input::kUsageCount`, `256`, on, and an argument that isn't one, does
  /// nothing; otherwise the change is queued (`SimInput::Push()`).
  kKey,
  /// `type`: text typed, a key at a time, in place of what was left to type
  /// (`Typist::Start()`); the argument is the text, blanks and all.
  kType,
  /// `mouse`: the mouse moved (`ReadMouseArgument()`, `SimInput::Move()`); an
  /// argument that isn't one does nothing.
  kMouse,
  /// `shot`: a screenshot of what is shown, to the path the argument names
  /// (`SimPicture::SaveScreenshot()`); the simulator reports
  /// `"saved "` or `"could not save "` with the path.
  kShot,
  /// `audio`: the sound output's statistics, reported to the standard error
  /// as `"audio written "` and `" frames presented"` lines, which
  /// `tests/desktop/run.py` reads (`Simulator::ReportSound`).
  kAudio,
  /// `webui`: a request from the admin's web UI (`ReadWebUiRequest()`); another
  /// argument does nothing.
  kWebUi,
  /// `run`: the NeXT starts again from the disk image at the path the
  /// argument names (`prvsly_next_request_start_from()`), which is cut to
  /// 599 characters there.
  kRun,
  /// `f12`: the Control Board closes with the machine after the one set chosen
  /// in its Machine panel, the NeXTcube after the NeXT Computer, a change
  /// that needs the NeXT started again, and then does what the argument
  /// names (`ReadF12Closing()`, `machine::CloseWithSettings()`); another
  /// argument does nothing. It closes the menu without its keys, which the
  /// tests of the menu itself press (`test_menu` in `tests/desktop/run.py`).
  kF12,
  /// `quit`: the end of the test. The simulator reports `"[sim] quit at
  /// frame "` with the frame and the time, and ends with status `0`. A
  /// script that ends without it leaves the NeXT running until it passes
  /// frame 2000000 (`kFrameLimit` in `simulator.cpp`), which ends it with
  /// status `1`.
  kQuit,
};

/** @brief A script's line, read. */
struct ScriptLine {
  /// The display refresh it runs at, any `long` written in decimal; `0` by
  /// default. A frame already passed runs at the next refresh.
  long frame = 0;
  /// What it does; `kQuit` by default.
  ScriptCommand command = ScriptCommand::kQuit;
  /// What follows the command and one blank, so text typed keeps its own
  /// blanks; empty if nothing follows, and empty by default. It points into
  /// the line read, which the simulator keeps until the line has run.
  std::string_view argument;
};

/** @brief A key command's argument. */
struct KeyArgument {
  /// The key's USB HID usage, any `unsigned`, written in decimal or as `0x`
  /// and hexadecimal; `0` by default. The simulator queues only usages below
  /// `256` (`input::kUsageCount`).
  unsigned usage = 0;
  /// `true` for pressed, from any number but `0`; `false`, the default, for
  /// let go, from `0`.
  bool pressed = false;
};

/** @brief A mouse command's argument. */
struct MouseArgument {
  /// Rightwards, in the mouse's counts, negative leftwards, any `int`; `0`
  /// by default.
  int dx = 0;
  /// Downwards, negative upwards, any `int`; `0` by default.
  int dy = 0;
  /// The buttons held, any `unsigned`: bit `0` left, `1` right, `2` middle;
  /// `SimInput::Move()` keeps only those three bits. `0`, none, by default.
  unsigned buttons = 0;
};

/**
 * @brief A web UI command's request, as `Simulator::Run` passes it to the
 *        emulator.
 */
enum class WebUiRequest : std::uint8_t {
  /// `reboot`: restart the machine
  /// (`prvsly_next_request_power(PRVSLY_POWER_RESTART)`), once the NeXT has
  /// switched itself off where it runs. Once the NeXT's files are written
  /// out, the simulator reports `"[sim] reboot requested at frame "` and
  /// ends with status `0`.
  kReboot,
  /// `reboot-at-once`: restart the machine at once, without asking the NeXT
  /// to switch itself off (`prvsly_next_request_restart_at_once()`), as the
  /// admin's `POST /api/pi/reboot` does. Once the NeXT's files are written
  /// out, the simulator reports `"[sim] reboot requested at frame "` and
  /// ends with status `0`.
  kRebootAtOnce,
  /// `coldstart`: start the NeXT again, as switching it off and on does
  /// (`prvsly_next_request_restart()`).
  kColdStart,
};

/**
 * @brief What an `f12` command's menu closes with, as `Simulator::Run`
 *        passes it to `machine::CloseWithSettings()`.
 */
enum class F12Closing : std::uint8_t {
  kClose,              ///< `close`: the menu only closes, as Hide, Escape or F12 close it.
  kRestartNext,        ///< `restart-next`: Restart NeXT, answered yes.
  kRestartPreviously,  ///< `restart-previously`: Restart Previously, answered yes.
  kPowerOff,           ///< `power-off`: Power Off, answered yes.
};

/**
 * @brief Reads a script's line.
 * @param line The line, any text, without its line end. Its words are
 *        separated by spaces and tabs (`kBlanks` in `script_line.cpp`).
 * @return It, or `std::nullopt` for a line that is left out: an empty one,
 *         one whose first word starts with `'#'`, one whose first word isn't
 *         a whole number in decimal, and one whose second word isn't a
 *         command.
 */
[[nodiscard]] std::optional<ScriptLine> ReadScriptLine(std::string_view line);

/**
 * @brief Reads a key command's argument.
 * @param argument `"<usage> <0|1>"`: the usage in decimal or as `0x` and
 *        hexadecimal, then any number in decimal. Words after them are left
 *        aside.
 * @return It, or `std::nullopt` if either word is missing or isn't such a
 *         number.
 */
[[nodiscard]] std::optional<KeyArgument> ReadKeyArgument(std::string_view argument);

/**
 * @brief Reads a mouse command's argument.
 * @param argument `"<dx> <dy> <buttons>"`, each in decimal, `dx` and `dy` an
 *        `int` and `buttons` an `unsigned`. Words after them are left aside.
 * @return It, or `std::nullopt` if a word is missing or isn't such a number.
 */
[[nodiscard]] std::optional<MouseArgument> ReadMouseArgument(std::string_view argument);

/**
 * @brief Reads a web UI command's request.
 * @param argument `"reboot"`, `"reboot-at-once"` or `"coldstart"` as its
 *        first word; words after it are left aside.
 * @return The request, or `std::nullopt` for any other word.
 */
[[nodiscard]] std::optional<WebUiRequest> ReadWebUiRequest(std::string_view argument);

/**
 * @brief Reads an `f12` command's argument.
 * @param argument `"close"`, `"restart-next"`, `"restart-previously"` or
 *        `"power-off"` as its first word; words after it are left aside.
 * @return What the menu closes with, or `std::nullopt` for any other word.
 */
[[nodiscard]] std::optional<F12Closing> ReadF12Closing(std::string_view argument);

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_SCRIPT_SCRIPT_LINE_HPP_
