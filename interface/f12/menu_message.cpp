/**
 * @file menu_message.cpp
 * @brief The Control Board's messages: see `menu_message.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_message.hpp"

#include "core/input/usages.h"
#include "interface/admin-disks/disk_reasons.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace prvsly::f12 {

namespace {

/**
 * @brief A message laid out as the mockup has it, with its words.
 * @param layout Where its parts stand, and its words.
 * @return The message, its acting button taking Return, as it is the way on;
 *         its buttons answer nothing yet.
 */
Message MessageOf(const PanelLayout &layout) {
  Message message{.layout = layout, .panel = WordsOf(layout)};
  message.panel.returns = true;
  return message;
}

/// The system the mockup's first start messages name, which the first start's
/// own stands in place of: `"NeXTSTEP 3.3"`.
constexpr std::string_view kSystemSample = "NeXTSTEP 3.3";
/// How far the mockup's fetch is: `"23 %, 14 of 61 MB"`.
constexpr std::string_view kFetchingSample = "23 %, 14 of 61 MB";
/// How far the mockup's unpacking is: `"41 %, 825 of 2013 MB"`.
constexpr std::string_view kUnpackingSample = "41 %, 825 of 2013 MB";
/// The Wi-Fi network the mockup names: `"MyNet"`.
constexpr std::string_view kWifiSample = "MyNet";
/// Why the mockup's first start failed: `"no source answered"`.
constexpr std::string_view kReasonSample = "no source answered";
/// Why it failed where the record names no reason the menu has words for:
/// `"the log says why"`.
constexpr std::string_view kReasonUnknown = "the log says why";

/// The bytes in a megabyte, as the messages count them: `1000000`, a decimal
/// megabyte, as an archive's size is given.
constexpr std::uint64_t kBytesPerMegabyte = 1000000;
/// A whole: `100` percent.
constexpr std::uint64_t kPercent = 100;

/** @brief A reason the admin's record names, and the words a message says it in. */
struct ReasonWords {
  std::string_view reason{};  ///< The reason (`disk_reasons.hpp`); empty by default.
  std::string_view words{};   ///< What the message says after "could not be fetched: "; empty by default.
};

/// The reasons a first start fails for, in words.
constexpr std::array<ReasonWords, 5> kReasonWords{{
    {.reason = admin::kReasonCannotFetch, .words = kReasonSample},
    {.reason = admin::kReasonNotWhatWasExpected, .words = "no source sent the archive expected"},
    {.reason = admin::kReasonCannotUnpack, .words = "its disk could not be unpacked onto the card"},
    {.reason = admin::kReasonNoRoom, .words = "the card has too little room for its disk"},
    {.reason = admin::kReasonNoDiskInTheArchive, .words = "its archive holds no disk"},
}};

/**
 * @brief Why the first start failed, in words.
 * @param start The first start.
 * @return The words for its reason; `kReasonUnknown` for none and for one
 *         without words.
 */
std::string_view ReasonWordsOf(const prvsly_first_start &start) {
  const std::string_view reason = start.reason == nullptr ? std::string_view{} : std::string_view{start.reason, start.reason_bytes};
  const auto found = std::ranges::find_if(kReasonWords, [reason](const ReasonWords &each) { return each.reason == reason; });
  return found == kReasonWords.end() ? kReasonUnknown : found->words;
}

/**
 * @brief The share of the bytes done.
 * @param start The first start.
 * @return From `0` to `1`; `0` while the bytes in all are not known.
 */
double ShareOf(const prvsly_first_start &start) {
  if (start.of == 0) {
    return 0.0;
  }
  return std::min(static_cast<double>(start.done) / static_cast<double>(start.of), 1.0);
}

/**
 * @brief A count of bytes in whole megabytes, rounded.
 * @param bytes The bytes.
 * @return The megabytes.
 */
std::uint64_t MegabytesOf(std::uint64_t bytes) { return (bytes + (kBytesPerMegabyte / 2)) / kBytesPerMegabyte; }

/**
 * @brief Writes how far the first start is, as `"23 %, 14 of 61 MB"`.
 * @param line Where, at the end of what it holds.
 * @param start The first start.
 */
void WriteProgress(TextLine &line, const prvsly_first_start &start) {
  const std::uint64_t percent = start.of == 0 ? 0 : std::min(start.done * kPercent / start.of, kPercent);
  line << percent << " %, " << MegabytesOf(start.done) << " of " << MegabytesOf(start.of) << " MB";
}

/** @brief A sample of the mockup's words, and what stands in its place. */
struct Sample {
  std::string_view sample{};  ///< The mockup's words; empty by default.
  std::string_view value{};   ///< What replaces them; empty by default.
};

/**
 * @brief Writes words with every sample in them replaced.
 * @param line Where, at the end of what it holds.
 * @param text The words.
 * @param samples The samples, none of them empty.
 */
void WriteReplaced(TextLine &line, std::string_view text, std::span<const Sample> samples) {
  while (!text.empty()) {
    const auto found = std::ranges::find_if(samples, [text](const Sample &each) { return text.starts_with(each.sample); });
    if (found == samples.end()) {
      line << text.front();
      text.remove_prefix(1);
    } else {
      line << found->value;
      text.remove_prefix(found->sample.size());
    }
  }
}

}  // namespace

FirstStartMessage ChooseFirstStartMessage(const prvsly_first_start &start, double network_seconds) {
  switch (start.phase) {
    case PRVSLY_FIRST_START_NETWORK:
      if (start.wifi == 0) {
        return start.cable == 0 ? FirstStartMessage::NoNetwork : FirstStartMessage::Waiting;
      }
      return network_seconds >= kFirstStartWifiSeconds ? FirstStartMessage::NoWifi : FirstStartMessage::Waiting;
    case PRVSLY_FIRST_START_FETCHING:
      return FirstStartMessage::Fetching;
    case PRVSLY_FIRST_START_UNPACKING:
      return FirstStartMessage::Unpacking;
    case PRVSLY_FIRST_START_FAILED:
      return FirstStartMessage::Failed;
    default:
      return FirstStartMessage::Waiting;
  }
}

Message FirstStartMessageOf(const prvsly_first_start &start, FirstStartMessage chosen, TextLine &first_line) {
  Message message = MessageOf(FirstStartLayout(chosen));
  TextLine progress;
  WriteProgress(progress, start);
  const std::array<Sample, 5> samples{{
      {.sample = kSystemSample, .value = start.system == nullptr ? std::string_view{} : std::string_view{start.system}},
      {.sample = kFetchingSample, .value = progress.View()},
      {.sample = kUnpackingSample, .value = progress.View()},
      {.sample = kWifiSample, .value = start.wifi_name == nullptr ? std::string_view{} : std::string_view{start.wifi_name}},
      {.sample = kReasonSample, .value = ReasonWordsOf(start)},
  }};
  first_line = TextLine{};
  WriteReplaced(first_line, message.panel.text, samples);
  message.panel.text = first_line.View();
  message.safe = Reply::PowerOff;
  message.again_after_menu = true;
  switch (chosen) {
    case FirstStartMessage::NoNetwork:
    case FirstStartMessage::NoWifi:
      message.acting = Reply::NetworkPanel;
      break;
    case FirstStartMessage::Failed:
      message.acting = Reply::TryAgain;
      break;
    case FirstStartMessage::Fetching:
    case FirstStartMessage::Unpacking:
      message.acting = Reply::Menu;
      message.share = ShareOf(start);
      break;
    case FirstStartMessage::Waiting:
      message.acting = Reply::Menu;
      break;
  }
  return message;
}

Message MessageFor(prvsly_stop stop, std::string_view why) {
  Message message = MessageOf(MessageLayout(stop));
  switch (stop) {
    case PRVSLY_STOP_SWITCHED_OFF:
      message.safe = Reply::PowerOff;
      message.acting = Reply::SwitchOn;
      break;
    case PRVSLY_STOP_HALTED:
      message.safe = Reply::MachinePanel;
      message.acting = Reply::SwitchOn;
      break;
    default:
      message.panel.text = why;
      message.safe = Reply::PowerOff;
      message.acting = Reply::RestartPreviously;
      message.again_after_menu = true;
      break;
  }
  return message;
}

Message NoStartDiskMessage(prvsly_start_disk disk) {
  Message message = MessageOf(NoStartDiskLayout(disk));
  message.safe = Reply::SwitchOn;
  message.acting = Reply::DisksPanel;
  return message;
}

Reply MessageInput::Key(unsigned usage) {
  switch (usage) {
    case PRVSLY_USAGE_TAB:
    case PRVSLY_USAGE_LEFT:
    case PRVSLY_USAGE_RIGHT:
      m_bActingFocused = !m_bActingFocused;
      return Reply::Moved;
    case PRVSLY_USAGE_RETURN:
    case PRVSLY_USAGE_KEYPAD_ENTER:
      return m_pMessage->acting;
    case PRVSLY_USAGE_SPACE:
      return m_bActingFocused ? m_pMessage->acting : m_pMessage->safe;
    case PRVSLY_USAGE_F12:
      return Reply::Menu;
    default:
      return Reply::None;
  }
}

Reply MessageInput::Click(MenuSize area, nextstep::Point tip) const {
  const QuestionButtons buttons = QuestionButtonsOf(m_pMessage->layout, m_pMessage->panel);
  const nextstep::Point offset = AttentionOffset(area);
  const nextstep::Point in_mockup{.column = tip.column - offset.column, .row = tip.row - offset.row};
  if (Contains(buttons.safe, in_mockup)) {
    return m_pMessage->safe;
  }
  if (Contains(buttons.acting, in_mockup)) {
    return m_pMessage->acting;
  }
  return Reply::None;
}

}  // namespace prvsly::f12
