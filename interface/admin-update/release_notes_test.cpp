/**
 * @file release_notes_test.cpp
 * @brief Tests a release's notes as the notes window reads them (`release_notes.hpp`): one language, without the section about updating, several releases as one document, and the runs of releases with the same first paragraph.
 *
 * Every expected text is what the Python admin's function of the same purpose
 * in `admin/previously/release.py` returns for the same input, so both
 * admins give the page the same notes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-update/release_notes.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::CombinedNotes;
using prvsly::admin::NotesIn;
using prvsly::admin::NotesRuns;
using prvsly::admin::ReadReleaseVersion;
using prvsly::admin::Release;
using prvsly::admin::WithoutUpdating;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "release notes";

/// Notes in English with a German and a Swedish block after them, as a release carries them.
constexpr std::string_view kTranslated =
    "## What changed\n\nThe disk is faster.\n\n"
    "<details lang=\"de\">\n<summary>Deutsch</summary>\n\n## Was sich geändert hat\n\nDie Platte ist schneller.\n\n</details>\n"
    "<details lang=\"sv\"><summary>Svenska</summary>\n\nDisken är snabbare.\n</details>\n";

/**
 * @brief A release with a version and notes.
 * @param version Its version.
 * @param notes Its notes.
 * @return The release.
 */
Release ReleaseOf(std::string_view version, std::string_view notes) {
  return Release{.version = ReadReleaseVersion(version).value_or(prvsly::admin::ReleaseVersion{}), .notes = std::string{notes}};
}

/** @brief Checks the notes in one language. */
void TestNotesInALanguage() {
  Check(NotesIn(kTranslated, "de") == "## Was sich geändert hat\n\nDie Platte ist schneller.", kName, "a language with a block reads its block without the summary, stripped");
  Check(NotesIn(kTranslated, "sv") == "Disken är snabbare.", kName, "a block whose summary follows at once reads as well");
  Check(NotesIn(kTranslated, "") == "## What changed\n\nThe disk is faster." && NotesIn(kTranslated, "fr") == NotesIn(kTranslated, ""), kName,
        "English, and a language without a block, read the notes with every block taken out");
  Check(NotesIn("  Plain notes.\n", "de") == "Plain notes.", kName, "notes without blocks read as they are, stripped");
  Check(NotesIn("<details lang=\"DE\"><summary>x</summary>y</details>", "de") == "<details lang=\"DE\"><summary>x</summary>y</details>", kName,
        "a code that is not two lowercase letters is no block");
  Check(NotesIn("<details lang=\"de\"><summary>x</summary>never closed", "") == "<details lang=\"de\"><summary>x</summary>never closed", kName, "a block that never closes is no block");
}

/** @brief Checks that the section about updating is taken out, wherever it stands and in each language. */
void TestWithoutUpdating() {
  Check(WithoutUpdating("Intro.\n\n## Updating\n\nPress Update.\n\n## Fixed\n\nA bug.\n") == "Intro.\n\n## Fixed\n\nA bug.", kName, "a section in the middle goes up to the next heading");
  Check(WithoutUpdating("Intro.\n\n## Aktualisieren  \nDrücke.\n") == "Intro.", kName, "a section at the end goes to the end, blanks after its heading allowed");
  Check(WithoutUpdating("## Mettre à jour\nx\n## Uppdatera\ny\n## Rest\nz") == "## Rest\nz", kName, "two sections in a row both go");
  Check(WithoutUpdating("Intro.\n## Updating soon\nStays.\n") == "Intro.\n## Updating soon\nStays.", kName, "a heading that only starts with the word stays");
  Check(WithoutUpdating("Intro. ## Updating\nStays.") == "Intro. ## Updating\nStays.", kName, "a heading inside a line is none");
}

/** @brief Checks several releases as one document. */
void TestCombined() {
  const std::vector<Release> releases{ReleaseOf("0.3.0", "New.\n\n## Updating\n\nPress."), ReleaseOf("0.2.1", kTranslated)};
  Check(CombinedNotes(releases, "de") == "# 0.3.0\n\nNew.\n\n# 0.2.1\n\n## Was sich geändert hat\n\nDie Platte ist schneller.", kName,
        "each release under its version, in the language and without the section about updating, joined by blank lines");
  Check(CombinedNotes({}, "").empty(), kName, "no release is an empty document");
}

/** @brief Checks the runs of releases whose English notes open with the same paragraph. */
void TestRuns() {
  const std::vector<Release> releases{ReleaseOf("1.3.0", "Own notes."), ReleaseOf("1.2.1", "Previously is a tool.\n \nFixed a."),
                                      ReleaseOf("1.2.0", "Previously is a tool.\n\nFixed b."), ReleaseOf("1.1.0", "Previously is a tool."), ReleaseOf("1.0.0", ""),
                                      ReleaseOf("0.9.0", "")};
  const std::vector<std::vector<std::string>> runs = NotesRuns(releases);
  Check(runs.size() == 4 && runs[0] == std::vector<std::string>{"1.3.0"} && runs[1] == std::vector<std::string>{"1.2.1", "1.2.0", "1.1.0"}, kName,
        "neighbors that open with the same paragraph share a run, newest first, and a blank line with blanks on it ends a paragraph");
  Check(runs[2] == std::vector<std::string>{"1.0.0"} && runs[3] == std::vector<std::string>{"0.9.0"}, kName, "releases without notes each stand alone");
}

}  // namespace

int main() {
  TestNotesInALanguage();
  TestWithoutUpdating();
  TestCombined();
  TestRuns();
  return prvsly::test::Finish();
}
