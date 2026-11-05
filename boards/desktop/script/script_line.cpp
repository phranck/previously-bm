/**
 * @file script_line.cpp
 * @brief A line of the desktop simulator's script: see `script_line.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/script/script_line.hpp"

#include "core/numbers/whole_number.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace prvsly::desktop {

namespace {

/// What separates a line's words: a space or a tab. `NextWord()` skips
/// them, and `ReadScriptLine()` drops one of them before the argument.
constexpr std::string_view kBlanks = " \t";
/// The commands by their words: `"key"`, `"type"`, `"mouse"`, `"shot"`,
/// `"audio"`, `"webui"`, `"run"`, `"f12"` and `"quit"`, each matched whole
/// and in lower case. `ReadScriptLine()` leaves out a line whose command is
/// none of them.
constexpr std::array<std::pair<std::string_view, ScriptCommand>, 9> kCommands{{
    {"key", ScriptCommand::kKey},
    {"type", ScriptCommand::kType},
    {"mouse", ScriptCommand::kMouse},
    {"shot", ScriptCommand::kShot},
    {"audio", ScriptCommand::kAudio},
    {"webui", ScriptCommand::kWebUi},
    {"run", ScriptCommand::kRun},
    {"f12", ScriptCommand::kF12},
    {"quit", ScriptCommand::kQuit},
}};
/// The web UI's requests by their words: `"reboot"`, `"reboot-at-once"` and
/// `"coldstart"`, each matched whole and in lower case. `ReadWebUiRequest()`
/// gives none for any other word.
constexpr std::array<std::pair<std::string_view, WebUiRequest>, 3> kWebUiRequests{{
    {"reboot", WebUiRequest::kReboot},
    {"reboot-at-once", WebUiRequest::kRebootAtOnce},
    {"coldstart", WebUiRequest::kColdStart},
}};
/// What an `f12` command's menu closes with, by their words: `"close"`,
/// `"restart-next"`, `"restart-previously"` and `"power-off"`, each matched
/// whole and in lower case. `ReadF12Closing()` gives none for any other word.
constexpr std::array<std::pair<std::string_view, F12Closing>, 4> kF12Closings{{
    {"close", F12Closing::kClose},
    {"restart-next", F12Closing::kRestartNext},
    {"restart-previously", F12Closing::kRestartPreviously},
    {"power-off", F12Closing::kPowerOff},
}};

/**
 * @brief Takes a text's next word.
 * @param text The text, any; the blanks before the word and the word leave
 *        it, and what follows the word, the blanks after it first, stays.
 *        It is empty after its last word.
 * @return The word; empty at the text's end.
 */
std::string_view NextWord(std::string_view &text) {
  const std::size_t start = text.find_first_not_of(kBlanks);
  if (start == std::string_view::npos) {
    text = {};
    return {};
  }
  text.remove_prefix(start);
  const std::size_t end = std::min(text.find_first_of(kBlanks), text.size());
  const std::string_view word = text.substr(0, end);
  text.remove_prefix(end);
  return word;
}

/**
 * @brief Reads a number that is a whole word.
 * @tparam Number Its type: `long` for a frame, `int` for a key's state and
 *         the mouse's movement, `unsigned` for a usage and buttons.
 * @param word The word, decimal with a `'-'` for a negative signed number,
 *        or `0x` and hexadecimal where @p hex allows; no `'+'`.
 * @param hex `true` to allow `0x` and hexadecimal, `false` for decimal only.
 * @return The number, or `std::nullopt` if the word is empty, isn't such a
 *         number all through, or doesn't fit @p Number.
 */
template <typename Number>
std::optional<Number> ReadNumber(std::string_view word, bool hex) {
  return hex ? DecimalOrHexNumber<Number>(word) : WholeNumber<Number>(word);
}

/**
 * @brief What an argument's first word names in a table of words.
 * @tparam Meaning What the table's words name.
 * @tparam Count How many words the table has.
 * @param words The table: each word, matched whole and in lower case, and
 *        what it names.
 * @param argument The argument; words after its first are left aside.
 * @return What the first word names, or `std::nullopt` for a word the table
 *         doesn't have.
 */
template <typename Meaning, std::size_t Count>
std::optional<Meaning> MeaningOf(const std::array<std::pair<std::string_view, Meaning>, Count> &words,
                                 std::string_view argument) {
  const std::string_view word = NextWord(argument);
  for (const auto &[name, meaning] : words) {
    if (name == word) {
      return meaning;
    }
  }
  return std::nullopt;
}

}  // namespace

std::optional<ScriptLine> ReadScriptLine(std::string_view line) {
  std::string_view rest = line;
  const std::string_view frame_word = NextWord(rest);
  if (frame_word.empty() || frame_word.starts_with('#')) {
    return std::nullopt;
  }
  const std::optional<long> frame = ReadNumber<long>(frame_word, false);
  const std::string_view command_word = NextWord(rest);
  if (!frame) {
    return std::nullopt;
  }
  for (const auto &[word, command] : kCommands) {
    if (word == command_word) {
      // The argument starts after one blank, so text typed keeps its own.
      return ScriptLine{.frame = *frame, .command = command, .argument = rest.empty() ? rest : rest.substr(1)};
    }
  }
  return std::nullopt;
}

std::optional<KeyArgument> ReadKeyArgument(std::string_view argument) {
  const std::optional<unsigned> usage = ReadNumber<unsigned>(NextWord(argument), true);
  const std::optional<int> pressed = ReadNumber<int>(NextWord(argument), false);
  if (!usage || !pressed) {
    return std::nullopt;
  }
  return KeyArgument{.usage = *usage, .pressed = *pressed != 0};
}

std::optional<MouseArgument> ReadMouseArgument(std::string_view argument) {
  const std::optional<int> dx = ReadNumber<int>(NextWord(argument), false);
  const std::optional<int> dy = ReadNumber<int>(NextWord(argument), false);
  const std::optional<unsigned> buttons = ReadNumber<unsigned>(NextWord(argument), false);
  if (!dx || !dy || !buttons) {
    return std::nullopt;
  }
  return MouseArgument{.dx = *dx, .dy = *dy, .buttons = *buttons};
}

std::optional<WebUiRequest> ReadWebUiRequest(std::string_view argument) { return MeaningOf(kWebUiRequests, argument); }

std::optional<F12Closing> ReadF12Closing(std::string_view argument) { return MeaningOf(kF12Closings, argument); }

}  // namespace prvsly::desktop
