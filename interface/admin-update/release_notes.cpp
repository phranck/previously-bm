/**
 * @file release_notes.cpp
 * @brief A release's notes as the notes window reads them: see `release_notes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/release_notes.hpp"

#include "core/text/trim.hpp"

#include <algorithm>
#include <cctype>
#include <optional>

namespace prvsly::admin {

namespace {

/// What `str.strip()` takes off both ends that notes hold: the ASCII white space and the four separators U+001C to U+001F.
constexpr std::string_view kBlanks = " \t\n\v\f\r\x1C\x1D\x1E\x1F";

/// What opens a translation, before its language's code.
constexpr std::string_view kDetailsOpen = "<details lang=\"";

/// What follows the code.
constexpr std::string_view kDetailsOpenEnd = "\">";

/// The letters of a language's code: `2`, as the Python admin's `[a-z]{2}`.
constexpr std::size_t kLanguageLetters = 2;

/// What opens a translation's summary, after white space.
constexpr std::string_view kSummaryOpen = "<summary>";

/// What closes it.
constexpr std::string_view kSummaryClose = "</summary>";

/// What closes a translation.
constexpr std::string_view kDetailsClose = "</details>";

/// What starts a heading of a section, at a line's start.
constexpr std::string_view kSectionHeading = "## ";

/// What a release's version is headed with in a combined document.
constexpr std::string_view kVersionHeading = "# ";

/// What ends a line.
constexpr char kLineEnd = '\n';

/// What stands between a heading and its notes, and between two releases: a blank line.
constexpr std::string_view kBlankLine = "\n\n";

/** @brief One translation block in a release's notes. */
struct Translation {
  std::size_t begin = 0;              ///< Where the block starts; `0` by default.
  std::size_t end = 0;                ///< Where it ends, after `kDetailsClose`; `0` by default.
  std::string_view language{};        ///< Its language's code; empty by default.
  std::string_view text{};            ///< What stands between `kSummaryClose` and `kDetailsClose`; empty by default.
};

/// The blanks and tabs that may follow a heading and stand on a line counted as empty, as the Python admin's `[ \t]`.
constexpr std::string_view kBlanksAndTabs = " \t";

/**
 * @brief Text with white space taken off both ends, as `str.strip()` takes it off.
 * @param text Any text.
 * @return The text between.
 */
std::string Stripped(std::string_view text) { return std::string{TrimmedText(text, kBlanks)}; }

/**
 * @brief The translation block that starts at a place, as the Python admin's `TRANSLATION` matches it there.
 * @param notes The notes.
 * @param begin Where `kDetailsOpen` starts.
 * @return The block; none where the text there is no whole block.
 */
std::optional<Translation> TranslationAt(std::string_view notes, std::size_t begin) {
  std::size_t place = begin + kDetailsOpen.size();
  const std::string_view code = notes.substr(place, kLanguageLetters);
  if (code.size() != kLanguageLetters || !std::ranges::all_of(code, [](char byte) { return byte >= 'a' && byte <= 'z'; })) {
    return std::nullopt;
  }
  place += kLanguageLetters;
  if (notes.substr(place, kDetailsOpenEnd.size()) != kDetailsOpenEnd) {
    return std::nullopt;
  }
  place += kDetailsOpenEnd.size();
  place = std::min(notes.find_first_not_of(kBlanks, place), notes.size());
  if (notes.substr(place, kSummaryOpen.size()) != kSummaryOpen) {
    return std::nullopt;
  }
  const std::size_t summary_end = notes.find(kSummaryClose, place + kSummaryOpen.size());
  if (summary_end == std::string_view::npos) {
    return std::nullopt;
  }
  const std::size_t text_begin = summary_end + kSummaryClose.size();
  const std::size_t text_end = notes.find(kDetailsClose, text_begin);
  if (text_end == std::string_view::npos) {
    return std::nullopt;
  }
  return Translation{.begin = begin, .end = text_end + kDetailsClose.size(), .language = code, .text = notes.substr(text_begin, text_end - text_begin)};
}

/**
 * @brief Every translation block, in order, as `TRANSLATION.findall()` finds them.
 * @param notes The notes.
 * @return The blocks, none overlapping.
 */
std::vector<Translation> TranslationsIn(std::string_view notes) {
  std::vector<Translation> found{};
  std::size_t place = notes.find(kDetailsOpen);
  while (place != std::string_view::npos) {
    if (const std::optional<Translation> block = TranslationAt(notes, place)) {
      found.push_back(*block);
      place = notes.find(kDetailsOpen, block->end);
    } else {
      place = notes.find(kDetailsOpen, place + 1);
    }
  }
  return found;
}

/**
 * @brief Where the heading of a section about updating ends, where one starts at a place.
 * @param notes The notes.
 * @param line Where a line starts.
 * @return Where the next line starts, after the heading and the blanks or tabs after it; none where the line is no such heading or has no line feed.
 */
std::optional<std::size_t> UpdatingHeadingEnd(std::string_view notes, std::size_t line) {
  const std::string_view rest = notes.substr(line);
  if (!rest.starts_with(kSectionHeading)) {
    return std::nullopt;
  }
  for (const std::string_view heading : kUpdatingHeadings) {
    if (!rest.substr(kSectionHeading.size()).starts_with(heading)) {
      continue;
    }
    const std::size_t place = notes.find_first_not_of(kBlanksAndTabs, line + kSectionHeading.size() + heading.size());
    if (place != std::string_view::npos && notes.substr(place).starts_with(kLineEnd)) {
      return place + 1;
    }
  }
  return std::nullopt;
}

/**
 * @brief Where the next section starts.
 * @param notes The notes.
 * @param from A line's start.
 * @return The first line's start from @p from on that starts with `kSectionHeading`; the end of @p notes where none does.
 */
std::size_t NextSection(std::string_view notes, std::size_t from) {
  std::size_t line = from;
  while (line < notes.size()) {
    if (notes.substr(line).starts_with(kSectionHeading)) {
      return line;
    }
    const std::size_t end = notes.find(kLineEnd, line);
    if (end == std::string_view::npos) {
      break;
    }
    line = end + 1;
  }
  return notes.size();
}

/**
 * @brief The first paragraph of a release's English notes, as the Python admin's `_opening()`.
 * @param notes The release's whole notes.
 * @return Its English notes up to the first line feed, blanks or tabs and line feed, stripped; empty for none.
 */
std::string Opening(std::string_view notes) {
  const std::string english = NotesIn(notes, {});
  std::size_t place = english.find(kLineEnd);
  while (place != std::string::npos) {
    const std::size_t after = english.find_first_not_of(kBlanksAndTabs, place + 1);
    if (after != std::string::npos && std::string_view{english}.substr(after).starts_with(kLineEnd)) {
      return Stripped(std::string_view{english}.substr(0, place));
    }
    place = english.find(kLineEnd, place + 1);
  }
  return Stripped(english);
}

}  // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the notes, then the language, as the Python admin's notes_in() takes them.
std::string NotesIn(std::string_view notes, std::string_view language) {
  const std::vector<Translation> translations = TranslationsIn(notes);
  for (const Translation &translation : translations) {
    if (translation.language == language) {
      return Stripped(translation.text);
    }
  }
  std::string english{};
  std::size_t kept_from = 0;
  for (const Translation &translation : translations) {
    english.append(notes.substr(kept_from, translation.begin - kept_from));
    kept_from = translation.end;
  }
  english.append(notes.substr(kept_from));
  return Stripped(english);
}

std::string WithoutUpdating(std::string_view notes) {
  std::string kept{};
  std::size_t kept_from = 0;
  std::size_t line = 0;
  while (line < notes.size()) {
    if (const std::optional<std::size_t> heading_end = UpdatingHeadingEnd(notes, line)) {
      kept.append(notes.substr(kept_from, line - kept_from));
      kept_from = NextSection(notes, *heading_end);
      line = kept_from;
      continue;
    }
    const std::size_t end = notes.find(kLineEnd, line);
    if (end == std::string_view::npos) {
      break;
    }
    line = end + 1;
  }
  kept.append(notes.substr(std::min(kept_from, notes.size())));
  return Stripped(kept);
}

std::string CombinedNotes(std::span<const Release> releases, std::string_view language) {
  std::string combined{};
  for (const Release &release : releases) {
    if (!combined.empty()) {
      combined += kBlankLine;
    }
    combined += Stripped(std::string{kVersionHeading} + VersionText(release.version) + std::string{kBlankLine} + WithoutUpdating(NotesIn(release.notes, language)));
  }
  return combined;
}

std::vector<std::vector<std::string>> NotesRuns(std::span<const Release> releases) {
  std::vector<std::vector<std::string>> runs{};
  std::string opening_before{};
  for (const Release &release : releases) {
    std::string opening = Opening(release.notes);
    if (!runs.empty() && !opening.empty() && opening == opening_before) {
      runs.back().push_back(VersionText(release.version));
    } else {
      runs.push_back({VersionText(release.version)});
    }
    opening_before = std::move(opening);
  }
  return runs;
}

}  // namespace prvsly::admin
