/**
 * @file update_routes.cpp
 * @brief The routes of the update: see `update_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/update_routes.hpp"

#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-update/release_notes.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyInstalled = "installed";  ///< The release that runs, or `null` where the platform names none.
constexpr std::string_view kKeyPublished = "published";  ///< The newest release known, or `null` before the first answer.
constexpr std::string_view kKeyNewer = "newer";          ///< In the update, whether that release is newer than the one that runs; in the notes, the versions that are.
constexpr std::string_view kKeyProgress = "progress";    ///< The install's record, or `null`.
constexpr std::string_view kKeyAutomatic = "automatic";  ///< Whether the machine looks for releases on its own.
constexpr std::string_view kKeyJob = "job";              ///< The job `setup.asked` names.
constexpr std::string_view kKeyVersion = "version";      ///< The release whose notes these are, or `null`.
constexpr std::string_view kKeyNotes = "notes";          ///< Its notes, or the combined ones.
constexpr std::string_view kKeySince = "since";          ///< Whether the notes are every newer release's.
constexpr std::string_view kKeyVersions = "versions";    ///< Every run of releases, newest first.
constexpr std::string_view kKeyFirst = "first";          ///< A run's oldest release.
constexpr std::string_view kKeyLast = "last";            ///< A run's newest release.

constexpr std::string_view kQueryCheck = "check";        ///< The query's key that asks for a lookup.
constexpr std::string_view kQueryLanguage = "language";  ///< The query's key that names the page's language.
constexpr std::string_view kQuerySince = "since";        ///< The query's key that asks for every newer release's notes.
constexpr std::string_view kQueryVersion = "version";    ///< The query's key that names one release.
constexpr std::string_view kQueryYes = "1";              ///< The value of `check` and `since` that asks.

/// The letters of a language's code: `2`, as the `lang` of a release's `details` blocks names them.
constexpr std::size_t kLanguageLetters = 2;

/**
 * @brief The language a request for notes names.
 * @param query The request's query.
 * @return Its `language` where it is two lowercase ASCII letters; empty, English, for anything else.
 */
std::string LanguageOf(std::string_view query) {
  const std::string language = http::FormDecoded(http::QueryValue(query, kQueryLanguage).value_or(std::string_view{}));
  const bool code = language.size() == kLanguageLetters && std::ranges::all_of(language, [](char byte) { return byte >= 'a' && byte <= 'z'; });
  return code ? language : std::string{};
}

/**
 * @brief The version a request for notes names.
 * @param query The request's query.
 * @return Its `version`, decoded, where it has at most `kNotesVersionBytesMax` bytes; empty otherwise.
 */
std::string VersionOf(std::string_view query) {
  std::string version = http::FormDecoded(http::QueryValue(query, kQueryVersion).value_or(std::string_view{}));
  return version.size() <= kNotesVersionBytesMax ? version : std::string{};
}

}  // namespace

RouteAccess UpdateRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool reading = method == http::Method::kGet && (path == kUpdateRoute || path == kUpdatesRoute || path == kUpdateNotesRoute);
  const bool asking = method == http::Method::kPost && (path == kUpdateRoute || path == kUpdatesRoute || path == kUpdatesLookRoute);
  return reading || asking ? RouteAccess::kSession : RouteAccess::kNone;
}

void UpdateRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  const std::string_view query = request.head->query;
  const bool posted = request.head->method == http::Method::kPost;
  if (path == kUpdateNotesRoute) {
    WriteNotes(query, request.now, answer);
    return;
  }
  if (posted && path == kUpdatesRoute) {
    AnswerChoice(request.body, answer);
    return;
  }
  json::Writer &body = answer.Body();
  if (path == kUpdatesLookRoute) {
    m_Update.AskToLook(request.now);
    WriteChosen(true, body);
    return;
  }
  if (path == kUpdatesRoute) {
    body.BeginObject();
    body.Key(kKeyAutomatic);
    body.Bool(Automatic());
    body.EndObject();
    return;
  }
  if (posted) {
    const bool taken = m_Update.AskToInstall(request.now);
    answer.SetStatus(taken ? http::kStatusOk : http::kStatusConflict);
    body.BeginObject();
    body.Key(kAnswerKeyOk);
    body.Bool(taken);
    body.Key(kAnswerKeyReason);
    if (taken) {
      body.String(kReasonSetupAsked);
      body.Key(kKeyJob);
      body.String(kJobUpdateTool);
    } else {
      body.String(kReasonOneAtATime);
      answer.NameReason(kReasonOneAtATime);
    }
    WriteUpdate(body);
    body.EndObject();
    return;
  }
  if (http::QueryValue(query, kQueryCheck) == kQueryYes) {
    m_Update.AskToLook(request.now);
  }
  body.BeginObject();
  WriteUpdate(body);
  body.EndObject();
}

void UpdateRoutes::Tick(double now) {
  if (Automatic()) {
    m_Update.Watch(now);
  }
  m_Update.Tick(now);
}

bool UpdateRoutes::Automatic() {
  if (!m_Automatic) {
    m_Automatic = m_pChoice->Automatic();
  }
  return *m_Automatic;
}

void UpdateRoutes::AnswerChoice(std::string_view body, Answer &answer) {
  const std::optional<bool> chosen = ChoiceIn(body);
  if (!chosen) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const bool kept = m_pChoice->Keep(*chosen);
  if (kept) {
    m_Automatic = *chosen;
  }
  answer.SetStatus(kept ? http::kStatusOk : http::kStatusConflict);
  WriteChosen(kept, answer.Body());
}

void UpdateRoutes::WriteChosen(bool ok, json::Writer &body) {
  body.BeginObject();
  body.Key(kAnswerKeyOk);
  body.Bool(ok);
  body.Key(kKeyAutomatic);
  body.Bool(Automatic());
  body.EndObject();
}

void UpdateRoutes::WriteUpdate(json::Writer &body) const {
  const std::vector<Release> &known = m_Update.Known();
  body.Key(kKeyInstalled);
  json::WriteTextOrNull(body, m_Update.InstalledText());
  body.Key(kKeyPublished);
  if (known.empty()) {
    body.Null();
  } else {
    body.String(VersionText(known.front().version));
  }
  body.Key(kKeyNewer);
  body.Bool(!known.empty() && m_Update.NewerThanInstalled(known.front().version));
  body.Key(kKeyProgress);
  if (const JobRecord *record = m_Update.Record()) {
    WriteJobRecord(body, *record);
  } else {
    body.Null();
  }
}

void UpdateRoutes::WriteNotes(std::string_view query, double now, Answer &answer) {
  const std::vector<Release> &every = m_Update.Known();
  if (every.empty()) {
    m_Update.AskToLook(now);
  }
  const std::string language = LanguageOf(query);
  const std::string wanted = VersionOf(query);
  const bool since = http::QueryValue(query, kQuerySince) == kQueryYes;
  const std::vector<std::vector<std::string>> runs = NotesRuns(every);
  std::vector<Release> newer{};
  std::ranges::copy_if(every, std::back_inserter(newer), [this](const Release &release) { return m_Update.NewerThanInstalled(release.version); });

  std::optional<std::string> version{};
  std::string notes{};
  const bool combined = since && !newer.empty();
  if (combined) {
    version = VersionText(newer.front().version);
    notes = CombinedNotes(newer, language);
  } else if (!every.empty()) {
    const auto asked_for = std::ranges::find_if(runs, [&wanted](const std::vector<std::string> &run) { return std::ranges::find(run, wanted) != run.end(); });
    const auto chosen = asked_for == runs.end() ? every.end()
                                                : std::ranges::find_if(every, [&asked_for](const Release &release) { return VersionText(release.version) == asked_for->front(); });
    const Release &shown = chosen == every.end() ? every.front() : *chosen;
    version = VersionText(shown.version);
    notes = WithoutUpdating(NotesIn(shown.notes, language));
  }

  SendJson(answer, m_Bodies, [&](json::Writer &writer) {
    writer.BeginObject();
    writer.Key(kKeyVersion);
    json::WriteTextOrNull(writer, version.value_or(std::string{}));
    writer.Key(kKeyNotes);
    writer.String(notes);
    writer.Key(kKeySince);
    writer.Bool(combined);
    writer.Key(kKeyVersions);
    writer.BeginArray();
    for (const std::vector<std::string> &run : runs) {
      writer.BeginObject();
      writer.Key(kKeyFirst);
      writer.String(run.back());
      writer.Key(kKeyLast);
      writer.String(run.front());
      writer.EndObject();
    }
    writer.EndArray();
    writer.Key(kKeyInstalled);
    json::WriteTextOrNull(writer, m_Update.InstalledText());
    writer.Key(kKeyNewer);
    writer.BeginArray();
    for (const Release &release : newer) {
      writer.String(VersionText(release.version));
    }
    writer.EndArray();
    writer.EndObject();
  });
}

}  // namespace prvsly::admin
