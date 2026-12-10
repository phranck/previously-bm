/**
 * @file release_notes.hpp
 * @brief A release's notes as the page's notes window reads them: in one language, without the section about updating, several releases as one document, and the releases grouped by their pages.
 *
 * Each function does what the Python admin's function of the same purpose in
 * `release.py` does, so the page draws the same notes from either admin:
 * `NotesIn()` is `notes_in()`, `WithoutUpdating()` is `without_updating()`,
 * `CombinedNotes()` is `combined()` and `NotesRuns()` is `runs()`. A release
 * carries its notes in another language after the English ones, one HTML
 * `details` block per language, whose `lang` names it, with a `summary` first, which
 * GitHub shows collapsed. Pure, so `release_notes_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_NOTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_NOTES_HPP_

#include "interface/admin-update/release_list.hpp"

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// How a release's notes head the section that says how to update, in each of the page's languages, as the Python admin's `UPDATING_HEADINGS`.
inline constexpr std::array<std::string_view, 6> kUpdatingHeadings{"Updating", "Aktualisieren", "Mettre à jour", "Aggiornare", "Actualizar", "Uppdatera"};

/**
 * @brief A release's notes in one language.
 * @param notes The release's whole notes.
 * @param language The page's code for the language, such as `de`; empty for English.
 * @return The first `details` block whose `lang` is @p language, without its `summary`, white space stripped at both ends; where there is none, the notes with every such block taken out, stripped the same way.
 */
[[nodiscard]] std::string NotesIn(std::string_view notes, std::string_view language);

/**
 * @brief Notes without the section that says how to update.
 * @param notes Notes in one language.
 * @return @p notes without every section from a line `## ` and one of `kUpdatingHeadings`, with blanks or tabs after it, up to the next line that starts with `## ` or the end, white space stripped at both ends.
 */
[[nodiscard]] std::string WithoutUpdating(std::string_view notes);

/**
 * @brief The notes of several releases as one document.
 * @param releases Releases, newest first.
 * @param language The language, as `NotesIn()` takes it.
 * @return Each release as `# `, its version, a blank line and its notes in @p language without the section about updating, white space stripped, joined by blank lines.
 */
[[nodiscard]] std::string CombinedNotes(std::span<const Release> releases, std::string_view language);

/**
 * @brief The releases as the notes window offers them, one run per page of notes.
 * @param releases Releases, newest first.
 * @return The versions of each run, newest first, in that order; neighbors whose English notes open with the same first paragraph, which is not empty, share a run.
 */
[[nodiscard]] std::vector<std::vector<std::string>> NotesRuns(std::span<const Release> releases);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_NOTES_HPP_
