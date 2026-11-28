/**
 * @file log_rotation_test.cpp
 * @brief Tests how the log file is kept within its limit (`log_rotation.hpp`): boots one after another, each opening the file and writing lines, over files in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/log/log_rotation.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::LogFiles;
using prvsly::LogRotation;
using prvsly::test::Check;

constexpr const char *kName = "log rotation";
/// The limit the tests keep the file within: `100` bytes, so a few lines reach it.
constexpr std::uint32_t kLimit = 100;
/// How many lines a long boot writes: `40`, several limits' worth.
constexpr int kLongBootLines = 40;
/// The limit of the tests of an older file the card refuses: `1600` bytes, so a sixteenth of it, `100` bytes, takes
/// several lines.
constexpr std::uint32_t kWideLimit = 1600;
/// The most times the card is asked to keep the older file while the log file grows by one `kWideLimit` with it
/// refused: `17`, once as the file reaches the limit and once for each sixteenth of the limit it grows after.
constexpr int kMostKeepAttemptsPerLimit = 17;
/// The most lines a test of a refused older file writes: `1000`, far more than three `kWideLimit` of lines take.
constexpr int kMostLines = 1000;

/** @brief The log file and its older file in memory. */
class MemoryLogFiles final : public LogFiles {
public:
  std::string current;          ///< The log file; empty at the start.
  std::string older;            ///< The older file; empty at the start.
  bool current_there = false;   ///< Whether the log file is on the card; not at the start.
  bool older_there = false;     ///< Whether the older file is on the card; not at the start.
  bool keeping_fails = false;   ///< Whether `KeepAsOlder()` is refused; `false` by default.
  bool opening_fails = false;   ///< Whether `OpenToAppend()` is refused; `false` by default.
  bool starting_fails = false;  ///< Whether `StartAnew()` is refused; `false` by default.
  bool appending_fails = false; ///< Whether `Append()` is refused; `false` by default.

  /** @brief Opens the log file, made if missing. @return Its size. */
  std::optional<std::uint32_t> OpenToAppend() override {
    if (opening_fails) {
      return std::nullopt;
    }
    current_there = true;
    return static_cast<std::uint32_t>(current.size());
  }

  int keep_attempts = 0;        ///< How often `KeepAsOlder()` was called; `0` at the start.

  /** @brief Keeps the log file as the older one, unless refused, and counts the call. @return `false` if `keeping_fails`. */
  bool KeepAsOlder() override {
    ++keep_attempts;
    if (keeping_fails) {
      return false;
    }
    older = current;
    older_there = true;
    current.clear();
    current_there = false;
    return true;
  }

  /** @brief Opens the log file empty, unless refused. @return `false` if `starting_fails`. */
  bool StartAnew() override {
    if (starting_fails) {
      return false;
    }
    current.clear();
    current_there = true;
    return true;
  }

  /** @brief Writes at the log file's end, unless refused. @param text The text. @return `false` if `appending_fails`. */
  bool Append(std::span<const char> text) override {
    if (appending_fails) {
      return false;
    }
    current.append(text.begin(), text.end());
    return true;
  }

  /** @brief All the log the card holds. @return The older file, then the log file. */
  [[nodiscard]] std::string Both() const { return older + current; }
};

/**
 * @brief A line of the log, which names its boot and its number.
 * @param boot The boot's number.
 * @param line The line's number in the boot.
 * @return `"boot <boot> line <line>"` and a line feed.
 */
std::string Line(int boot, int line) { return "boot " + std::to_string(boot) + " line " + std::to_string(line) + "\n"; }

/**
 * @brief One boot: the file opened, then lines written.
 * @param files The files.
 * @param boot The boot's number, which its lines name.
 * @param lines How many lines it writes.
 * @return Whether the file opened and every line was written.
 */
bool Boot(MemoryLogFiles &files, int boot, int lines) {
  LogRotation log(files, kLimit);
  bool ok = log.Open();
  for (int line = 0; line < lines && ok; ++line) {
    ok = log.Write(Line(boot, line));
  }
  return ok;
}

void TestABootUnderTheLimitAppends() {
  MemoryLogFiles files;
  Check(Boot(files, 1, 2) && Boot(files, 2, 2), kName, "two short boots write their lines");
  Check(files.current.find("boot 1 line 1") != std::string::npos && files.current.find("boot 2 line 0") != std::string::npos && !files.older_there, kName,
        "under the limit the next boot appends, and no older file is made");
}

void TestTheBootAfterAFullFileKeepsThePreviousBoot() {
  MemoryLogFiles files;
  Check(Boot(files, 1, kLongBootLines), kName, "a long boot writes past what one file holds");
  Check(Boot(files, 2, 1), kName, "the next boot writes its line");
  Check(files.Both().find(Line(1, kLongBootLines - 1)) != std::string::npos, kName,
        "after the file reached the limit, the next boot still has the previous boot's last lines on the card");
  Check(files.older_there && files.older.find("boot 1 line") != std::string::npos, kName, "they are in the older file");
  Check(files.current.size() <= kLimit && files.older.size() <= kLimit, kName, "and neither file holds more than the limit");
}

void TestTheCardNeverHoldsMoreThanTwoLimits() {
  MemoryLogFiles files;
  bool within = true;
  for (int boot = 1; boot <= 5; ++boot) {
    LogRotation log(files, kLimit);
    within = log.Open() && within;
    for (int line = 0; line < kLongBootLines; ++line) {
      within = log.Write(Line(boot, line)) && within && files.current.size() <= kLimit && files.Both().size() <= 2 * kLimit;
    }
  }
  Check(within, kName, "over boots that each write several limits, the two files together never hold more than two limits");
  Check(files.current.find(Line(5, kLongBootLines - 1)) != std::string::npos, kName, "and the last line written is on the card");
}

/**
 * @brief Checks a log file whose older file the card refuses, as it does while the log or the older file is open for a
 *        download: the file grows on and loses no line, the card is asked again only as it grows, and once the older
 *        file is kept, all of it goes there.
 */
void TestARefusedOlderFileLosesNoLine() {
  MemoryLogFiles files;
  LogRotation log(files, kWideLimit);
  bool ok = log.Open();
  files.keeping_fails = true;
  int line = 0;
  while (ok && files.current.size() < 2 * std::size_t{kWideLimit} - kLimit && line < kMostLines) {
    ok = log.Write(Line(1, line++));
  }
  Check(ok && files.current.size() > kWideLimit && files.current.find(Line(1, 0)) != std::string::npos, kName,
        "with the older file refused, the log file grows past the limit and keeps every line");
  Check(files.keep_attempts > 0 && files.keep_attempts <= kMostKeepAttemptsPerLimit, kName,
        "the card is asked again only each time the file grew by a sixteenth of the limit");
  files.keeping_fails = false;
  while (ok && !files.older_there && line < kMostLines) {
    ok = log.Write(Line(1, line++));
  }
  Check(ok && files.older.find(Line(1, 0)) != std::string::npos && files.current.size() < kLimit, kName,
        "once the older file is kept, all the log goes there, and the log file starts anew");
}

/** @brief Checks that a log file the card never lets go of grows to two limits at most, and starts anew there. */
void TestARefusedOlderFileStaysWithinTwoLimits() {
  MemoryLogFiles files;
  files.keeping_fails = true;
  LogRotation log(files, kWideLimit);
  bool ok = log.Open();
  bool within = true;
  int line = 0;
  for (; line < kMostLines && ok; ++line) {
    ok = log.Write(Line(1, line));
    within = within && files.current.size() <= 2 * std::size_t{kWideLimit};
  }
  Check(ok && within, kName, "with the older file always refused, the log file never holds more than two limits");
  Check(files.current.find(Line(1, line - 1)) != std::string::npos, kName, "and the last line written is in it");
}

void TestWhatTheCardRefuses() {
  MemoryLogFiles unopened;
  unopened.opening_fails = true;
  Check(!Boot(unopened, 1, 1), kName, "a log file that cannot be opened is reported");
  MemoryLogFiles unwritten;
  unwritten.appending_fails = true;
  Check(!Boot(unwritten, 1, 1), kName, "a line the card does not take is reported");
  MemoryLogFiles full;
  full.current = std::string(kLimit, 'x');  // A file at the limit, as a boot that ended there leaves it.
  full.starting_fails = true;
  Check(!Boot(full, 2, 1), kName, "a full file that cannot be started anew is reported at the next start");
  MemoryLogFiles growing;
  LogRotation log(growing, kLimit);
  bool ok = log.Open();
  growing.starting_fails = true;
  for (int line = 0; line < kLongBootLines && ok; ++line) {
    ok = log.Write(std::string_view("a line of the log\n"));
  }
  Check(!ok, kName, "and so is a write past the limit while the Pi runs");
}

}  // namespace

int main() {
  TestABootUnderTheLimitAppends();
  TestTheBootAfterAFullFileKeepsThePreviousBoot();
  TestTheCardNeverHoldsMoreThanTwoLimits();
  TestARefusedOlderFileLosesNoLine();
  TestARefusedOlderFileStaysWithinTwoLimits();
  TestWhatTheCardRefuses();
  return prvsly::test::Finish();
}
