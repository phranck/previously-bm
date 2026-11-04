/**
 * @file log_rotation_test.cpp
 * @brief Tests how the log file is kept within its limit (`log_rotation.hpp`): boots one after another, each opening the file and writing lines, over files in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/log/log_rotation.hpp"
#include "core/testing/check.hpp"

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

  /** @brief Keeps the log file as the older one, unless refused. @return `false` if `keeping_fails`. */
  bool KeepAsOlder() override {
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
    const std::string text = "boot " + std::to_string(boot) + " line " + std::to_string(line) + "\n";
    ok = log.Write(text);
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
  Check(files.Both().find("boot 1 line " + std::to_string(kLongBootLines - 1) + "\n") != std::string::npos, kName,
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
      const std::string text = "boot " + std::to_string(boot) + " line " + std::to_string(line) + "\n";
      within = log.Write(text) && within && files.current.size() <= kLimit && files.Both().size() <= 2 * kLimit;
    }
  }
  Check(within, kName, "over boots that each write several limits, the two files together never hold more than two limits");
  Check(files.current.find("boot 5 line " + std::to_string(kLongBootLines - 1)) != std::string::npos, kName, "and the last line written is on the card");
}

void TestAnOlderFileThatCannotBeKept() {
  MemoryLogFiles files;
  files.keeping_fails = true;
  Check(Boot(files, 1, kLongBootLines), kName, "with the older file refused, the log still writes every line");
  Check(files.current.size() <= kLimit && files.current.find("boot 1 line " + std::to_string(kLongBootLines - 1)) != std::string::npos, kName,
        "the log file is started anew instead, within the limit, with the last line in it");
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
  TestAnOlderFileThatCannotBeKept();
  TestWhatTheCardRefuses();
  return prvsly::test::Finish();
}
