/**
 * @file replaced_file_test.cpp
 * @brief Runs whole card-file replacements over an in-memory FatFs fake.
 *
 * The fake injects errors before or after each mutation and can freeze after
 * any number of steps, as a card that lost power. The real replacement and
 * recovery code runs unchanged, including the admin's streamed file body.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/card_listed_file_store.hpp"
#include "boards/raspberry-pi/log/paths.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::test::Check;
namespace card = prvsly::card;

constexpr const char *kName = "replaced file";
constexpr std::string_view kPath = "/previously.cfg";
constexpr std::string_view kNewPath = "/previously.cfg.new";
constexpr std::string_view kBackupPath = "/previously.cfg.old";
constexpr std::string_view kOld = "the old content";
constexpr std::string_view kNew = "the new content";
constexpr int kNoFault = 0;
constexpr int kBefore = 1;
constexpr int kAfter = 2;
constexpr int kPowerStays = 100;
constexpr int kPlacementPowerCuts = 6;
constexpr int kWritePowerCuts = 8;

/** @brief One fake open file's path and position. */
struct OpenState {
  std::string path;        ///< Its card path.
  std::size_t offset = 0;  ///< Its next read or write position.
  bool writing = false;    ///< Whether it was opened to replace the file.
};

class FakeCard;
FakeCard *s_Card = nullptr;         ///< The card used by fake File calls; null between tests.
std::map<const FIL *, OpenState> s_Open;  ///< Open files by their FatFs object address.

/** @brief A card whose files and failures live only in host memory. */
class FakeCard {
public:
  /** @brief Makes this the card used by the fake File and free functions. */
  FakeCard() {
    s_Open.clear();
    s_Card = this;
  }

  /** @brief Drops any open fake file and disconnects this card. */
  ~FakeCard() {
    s_Open.clear();
    if (s_Card == this) {
      s_Card = nullptr;
    }
  }

  /** @brief What a path holds. @param path The path. @return Its content, or empty when absent. */
  [[nodiscard]] std::string At(std::string_view path) const {
    const auto found = files.find(path);
    return found == files.end() ? std::string{} : found->second;
  }

  /** @brief Whether a path exists. @param path The path. @return `true` if it does. */
  [[nodiscard]] bool Exists(std::string_view path) const { return files.contains(path); }

  /** @brief Counts one mutation and freezes the card when its power is gone. */
  bool Step() { return steps_left-- > 0; }

  /** @brief Takes the next injected result for an operation, or no fault. */
  int FaultFor(std::string_view operation) {
    const auto found = failures.find(operation);
    if (found == failures.end() || found->second.empty()) {
      return kNoFault;
    }
    const int fault = found->second.front();
    found->second.erase(found->second.begin());
    return fault;
  }

  std::map<std::string, std::string, std::less<>> files;  ///< Files by card path.
  std::map<std::string, std::vector<int>, std::less<>> failures;  ///< Per-operation faults: 0, 1 before, 2 after.
  std::vector<std::pair<std::size_t, std::size_t>> reads;  ///< Each read's file offset and byte count.
  std::vector<std::size_t> seeks;  ///< Each successful direct positioning.
  std::size_t opens = 0;            ///< Successful file opens.
  std::size_t closes = 0;           ///< Closed open files.
  int steps_left = kPowerStays;     ///< Mutations left before the card freezes.
};

}  // namespace

namespace prvsly::card {

File::~File() {
  if (m_bOpen) {
    static_cast<void>(Close());
  }
}

Result File::Open(std::string_view path, Mode mode) {
  if (m_bOpen) {
    static_cast<void>(Close());
  }
  m_bOpen = false;
  if (s_Card == nullptr) {
    return Result::Error;
  }
  if (mode == Mode::Read) {
    if (!s_Card->files.contains(path)) {
      return Result::NotFound;
    }
    m_bOpen = true;
    ++s_Card->opens;
    s_Open.insert_or_assign(&m_File, OpenState{.path = std::string{path}});
    return Result::Ok;
  }
  if (mode != Mode::Write || !s_Card->Step()) {
    return Result::Error;
  }
  const int fault = s_Card->FaultFor("open");
  if (fault == kBefore) {
    return Result::Error;
  }
  s_Card->files[std::string(path)] = {};
  if (fault == kAfter) {
    return Result::Error;
  }
  m_bOpen = true;
  ++s_Card->opens;
  s_Open.insert_or_assign(&m_File, OpenState{.path = std::string{path}, .writing = true});
  return Result::Ok;
}

Result File::Read(std::span<char> buffer, std::size_t &read) {
  read = 0;
  const auto state = s_Open.find(&m_File);
  if (!m_bOpen || state == s_Open.end() || s_Card == nullptr) {
    return Result::Invalid;
  }
  if (s_Card->FaultFor("read") != kNoFault) {
    return Result::Error;
  }
  const auto found = s_Card->files.find(state->second.path);
  if (found == s_Card->files.end() || state->second.offset > found->second.size()) {
    return Result::Error;
  }
  const std::size_t count = std::min(buffer.size(), found->second.size() - state->second.offset);
  const std::string_view piece{found->second.data() + state->second.offset, count};
  s_Card->reads.emplace_back(state->second.offset, count);
  std::copy_n(piece.begin(), count, buffer.begin());
  state->second.offset += count;
  read = count;
  return Result::Ok;
}

Result File::Write(std::span<const char> bytes) {
  const auto state = s_Open.find(&m_File);
  if (!m_bOpen || state == s_Open.end() || s_Card == nullptr) {
    return Result::Invalid;
  }
  if (!s_Card->Step()) {
    return Result::Error;
  }
  const int fault = s_Card->FaultFor("write");
  if (fault == kBefore) {
    return Result::Error;
  }
  const std::size_t count = fault == kAfter ? bytes.size() / 2 : bytes.size();
  std::string &content = s_Card->files[state->second.path];
  content.resize(state->second.offset + count);
  std::copy_n(bytes.begin(), count, std::next(content.begin(), static_cast<std::ptrdiff_t>(state->second.offset)));
  state->second.offset += count;
  return fault == kAfter ? Result::Error : Result::Ok;
}

std::uint32_t File::Size() const {
  const auto state = s_Open.find(&m_File);
  if (!m_bOpen || state == s_Open.end() || s_Card == nullptr) {
    return 0;
  }
  const auto found = s_Card->files.find(state->second.path);
  return found == s_Card->files.end() ? 0 : static_cast<std::uint32_t>(found->second.size());
}

bool File::AtEnd() const {
  const auto state = s_Open.find(&m_File);
  if (!m_bOpen || state == s_Open.end() || s_Card == nullptr) {
    return true;
  }
  const auto found = s_Card->files.find(state->second.path);
  return found == s_Card->files.end() || state->second.offset >= found->second.size();
}

Result File::Seek(std::uint64_t offset) {
  const auto state = s_Open.find(&m_File);
  if (!m_bOpen || state == s_Open.end() || s_Card == nullptr) {
    return Result::Invalid;
  }
  const auto found = s_Card->files.find(state->second.path);
  if (found == s_Card->files.end() || offset > found->second.size() || s_Card->FaultFor("seek") != kNoFault) {
    return Result::Error;
  }
  state->second.offset = static_cast<std::size_t>(offset);
  s_Card->seeks.push_back(state->second.offset);
  return Result::Ok;
}

Result File::Close() {
  const auto state = s_Open.find(&m_File);
  if (!m_bOpen || state == s_Open.end()) {
    return Result::Invalid;
  }
  const bool writing = state->second.writing;
  m_bOpen = false;
  s_Open.erase(state);
  if (s_Card != nullptr) {
    ++s_Card->closes;
  }
  if (!writing || s_Card == nullptr) {
    return Result::Ok;
  }
  if (!s_Card->Step()) {
    return Result::Error;
  }
  return s_Card->FaultFor("close") == kNoFault ? Result::Ok : Result::Error;
}

Result Rename(std::string_view from, std::string_view to) {
  if (s_Card == nullptr || !s_Card->Step()) {
    return Result::Error;
  }
  const int fault = s_Card->FaultFor("rename");
  if (fault == kBefore) {
    return Result::Error;
  }
  const auto found = s_Card->files.find(from);
  if (found == s_Card->files.end()) {
    return Result::NotFound;
  }
  if (s_Card->files.contains(to)) {
    return Result::Exists;
  }
  std::string content = found->second;
  s_Card->files.erase(found);
  s_Card->files.emplace(std::string(to), std::move(content));
  return fault == kAfter ? Result::Error : Result::Ok;
}

Result Remove(std::string_view path) {
  if (s_Card == nullptr || !s_Card->Step()) {
    return Result::Error;
  }
  const int fault = s_Card->FaultFor("remove");
  if (fault == kBefore) {
    return Result::Error;
  }
  const auto found = s_Card->files.find(path);
  if (found == s_Card->files.end()) {
    return Result::NotFound;
  }
  s_Card->files.erase(found);
  return fault == kAfter ? Result::Error : Result::Ok;
}

}  // namespace prvsly::card

namespace {

/** @brief What the real recovery read returned. */
struct Answer {
  bool opened = false;      ///< Whether a file opened.
  bool from_new = false;    ///< Whether the `.new` fallback supplied it.
  bool absent = false;      ///< Whether every candidate was absent.
  std::string text;         ///< Its complete test content.
};

/** @brief Reads one path through the real recovery function. */
Answer Read(std::string_view path = kPath) {
  std::array<char, 64> bytes{};
  const card::ReplacedRead read = card::ReadReplaced(path, bytes);
  return {.opened = read.opened,
          .from_new = read.from_new_file,
          .absent = read.absent,
          .text = std::string{bytes.data(), read.length}};
}

/** @brief Gives the fake card a complete old and new file. */
void PutOldAndNew(FakeCard &card) {
  card.files.emplace(std::string(kPath), std::string(kOld));
  card.files.emplace(std::string(kNewPath), std::string(kNew));
}

void TestSuccessfulReplacement() {
  FakeCard card;
  PutOldAndNew(card);
  Check(card::PutNewInPlace(kPath) && card.files.size() == 1 && card.At(kPath) == kNew, kName,
        "a successful replacement leaves only the new destination file");
  const Answer read = Read();
  Check(read.opened && read.text == kNew && !read.from_new, kName, "and the next read sees it at the destination");
}

void TestReplacementWithoutAnOldFile() {
  FakeCard card;
  card.files.emplace(std::string(kNewPath), std::string(kNew));
  Check(card::PutNewInPlace(kPath) && card.At(kPath) == kNew && !card.Exists(kBackupPath), kName,
        "a first file needs no backup and still takes its destination");
}

void TestReadPrecedence() {
  FakeCard card;
  PutOldAndNew(card);
  Check(Read().text == kOld && !Read().from_new, kName, "the destination wins over an unconfirmed new file");
  card.files.erase(std::string(kPath));
  Answer read = Read();
  Check(read.opened && read.from_new && read.text == kNew, kName, "the new fallback still covers a cut before an old file was moved");
  card.files.emplace(std::string(kBackupPath), std::string(kOld));
  Check(Read().text == kOld && !Read().from_new, kName, "a backup wins over the new fallback");
  card.files.emplace(std::string(kPath), std::string(kNew));
  Check(Read().text == kOld, kName, "a backup also wins over a complete destination until it is removed");
  card.files.clear();
  read = Read();
  Check(!read.opened && read.absent && read.text.empty(), kName, "with none of the three names the file is absent");
}

void TestNewRenameFailureRollsBack() {
  for (const int failure : {kBefore, kAfter}) {
    FakeCard card;
    PutOldAndNew(card);
    card.failures["rename"] = {kNoFault, kNoFault, failure};
    Check(!card::PutNewInPlace(kPath), kName, "a failed new rename reports failure before or after its mutation");
    Check(Read().text == kOld && !card.Exists(kBackupPath), kName, "and a working rollback restores the old destination");
  }
}

void TestFailedRollback() {
  FakeCard card;
  PutOldAndNew(card);
  card.failures["rename"] = {kNoFault, kNoFault, kBefore, kBefore};
  Check(!card::PutNewInPlace(kPath) && card.Exists(kBackupPath), kName, "a failed rollback leaves the backup on the card");
  Check(Read().text == kOld, kName, "and recovery still reads the old file");
}

void TestFailedRollbackRemoval() {
  FakeCard card;
  PutOldAndNew(card);
  card.failures["rename"] = {kNoFault, kNoFault, kAfter};
  card.failures["remove"] = {kBefore};
  Check(!card::PutNewInPlace(kPath) && card.At(kPath) == kNew && card.At(kBackupPath) == kOld, kName,
        "an ambiguous new rename plus failed cleanup leaves both complete files");
  Check(Read().text == kOld, kName, "the backup gives the failed replacement its old-content precedence");
}

void TestBackupRemovalFailure() {
  for (const int failure : {kBefore, kAfter}) {
    FakeCard card;
    PutOldAndNew(card);
    card.failures["remove"] = {failure};
    Check(!card::PutNewInPlace(kPath), kName, "a failed backup removal is not reported as a completed transition");
    Check(Read().text == (failure == kBefore ? kOld : kNew), kName, "whether it removed anything, recovery finds one complete file");
  }
}

void TestLeftBackupIsRestoredBeforeAnotherReplacement() {
  FakeCard without_destination;
  without_destination.files.emplace(std::string(kBackupPath), std::string(kOld));
  without_destination.files.emplace(std::string(kNewPath), std::string(kNew));
  Check(card::PutNewInPlace(kPath) && Read().text == kNew && !without_destination.Exists(kBackupPath), kName,
        "a backup without a destination is restored before another replacement");
  FakeCard with_destination;
  with_destination.files.emplace(std::string(kPath), std::string(kNew));
  with_destination.files.emplace(std::string(kBackupPath), std::string(kOld));
  with_destination.files.emplace(std::string(kNewPath), "the next new content");
  Check(card::PutNewInPlace(kPath) && Read().text == "the next new content" && !with_destination.Exists(kBackupPath), kName,
        "a destination beside a backup is replaced only after the old file is recoverable");
}

void TestPowerCutAtEveryPlacementStep() {
  for (int steps = 0; steps <= kPlacementPowerCuts; ++steps) {
    FakeCard card;
    PutOldAndNew(card);
    card.steps_left = steps;
    const bool placed = card::PutNewInPlace(kPath);
    const Answer read = Read();
    Check(read.opened && (read.text == kOld || read.text == kNew), kName,
          "a power cut around any placement step leaves a complete old or new file");
    Check(!placed || read.text == kNew, kName, "a reported success reads the new file");
  }
}

void TestPowerCutAtEveryWriteStep() {
  for (int steps = 0; steps <= kWritePowerCuts; ++steps) {
    FakeCard card;
    card.files.emplace(std::string(kPath), std::string(kOld));
    card.steps_left = steps;
    const bool written = card::WriteReplaced(kPath, std::span<const char>{kNew});
    const Answer read = Read();
    Check(read.opened && (read.text == kOld || read.text == kNew), kName,
          "a power cut around any write or placement step leaves a complete old or new file");
    Check(!written || read.text == kNew, kName, "a reported write success reads the new file");
  }
}

void TestIncompleteNewFileIsRemoved() {
  const std::array<std::pair<std::string_view, int>, 3> failures{{
      {"write", kBefore}, {"write", kAfter}, {"close", kBefore},
  }};
  for (const auto &[operation, failure] : failures) {
    FakeCard card;
    card.files.emplace(std::string(kPath), std::string(kOld));
    card.failures[std::string(operation)] = {failure};
    Check(!card::WriteReplaced(kPath, std::span<const char>{kNew}) && !card.Exists(kNewPath), kName,
          "a write or close failure removes the incomplete new file");
    Check(Read().text == kOld, kName, "and leaves the old file readable");
  }
}

/** @brief Checks every outcome of a replacement that compares the earlier content first. */
void TestConditionalReplacement() {
  {
    FakeCard card;
    card.files.emplace(std::string(kPath), std::string(kOld));
    const prvsly::TextChange change{.was = kOld, .becomes = kNew};
    Check(card::ReplaceIfUnchanged(kPath, change) == prvsly::Replacement::kReplaced && card.At(kPath) == kNew, kName,
          "unchanged content is replaced and the destination holds the new text");
  }
  {
    FakeCard card;
    const std::string changed = "another writer changed it";
    card.files.emplace(std::string(kPath), changed);
    const prvsly::TextChange change{.was = kOld, .becomes = kNew};
    Check(card::ReplaceIfUnchanged(kPath, change) == prvsly::Replacement::kChanged && card.At(kPath) == changed &&
              !card.Exists(kNewPath),
          kName, "content changed since the read stays untouched");
  }
  {
    FakeCard card;
    const prvsly::TextChange change{.was = kOld, .becomes = kNew};
    Check(card::ReplaceIfUnchanged(kPath, change) == prvsly::Replacement::kChanged && card.files.empty(), kName,
          "a file missing since the read counts as changed and is not recreated");
  }
  {
    FakeCard card;
    card.files.emplace(std::string(kPath), std::string(kOld));
    card.failures["write"] = {kBefore};
    const prvsly::TextChange change{.was = kOld, .becomes = kNew};
    Check(card::ReplaceIfUnchanged(kPath, change) == prvsly::Replacement::kFailed && card.At(kPath) == kOld, kName,
          "a failed replacement write leaves the old content in place");
  }
  const prvsly::TextChange change{.was = kOld, .becomes = kNew};
  Check(card::ReplaceIfUnchanged(kPath, change) == prvsly::Replacement::kFailed, kName,
        "an unavailable card reports a failed replacement");
}

/** @brief Checks that a removal leaves none of the three names a replacement uses, and reports a card that refuses one. */
void TestRemoval() {
  {
    FakeCard card;
    PutOldAndNew(card);
    card.files.emplace(std::string(kBackupPath), "the backup");
    Check(card::RemoveReplaced(kPath) && card.files.empty() && Read().absent, kName,
          "a removal takes the backup, the file and the new file, so the next read finds the file absent");
  }
  {
    FakeCard card;
    Check(card::RemoveReplaced(kPath) && card.files.empty(), kName, "a file that is not there is removed already");
  }
  {
    FakeCard card;
    card.files.emplace(std::string(kNewPath), std::string(kNew));
    Check(card::RemoveReplaced(kPath) && !card.Exists(kNewPath) && Read().absent, kName,
          "a new file left alone by a cut-off replacement goes too, as the read would fall back to it");
  }
  {
    FakeCard card;
    PutOldAndNew(card);
    card.failures["remove"] = {kNoFault, kBefore};
    Check(!card::RemoveReplaced(kPath) && card.At(kPath) == kOld && card.Exists(kNewPath), kName,
          "a refused removal reports failure and leaves the names it did not reach");
  }
  Check(!card::RemoveReplaced(kPath), kName, "an unavailable card reports a failed removal");
}

void TestAdminDownloadUsesTheSameRecovery() {
  FakeCard card;
  card.files.emplace(std::string(kPath), std::string(kNew));
  card.files.emplace(std::string(kBackupPath), std::string(kOld));
  prvsly::CardListedFileStore store;
  const prvsly::admin::ListedFileBody opened = store.Open(prvsly::admin::ListedFile::kSettings);
  Check(opened.opened.outcome == prvsly::admin::BodyOpen::kOpened && opened.opened.body != nullptr, kName,
        "the admin's streamed store opens the recoverable file");
  std::array<char, 32> bytes{};
  const std::size_t read = opened.opened.body->Read(0, bytes);
  Check(std::string_view{bytes.data(), read} == kOld, kName, "and it uses the same backup-first precedence");
  opened.opened.body->Release();
}

/** @brief Checks that each log is read from its own path, as the log's backup name is the older log's path. */
void TestLogsAreReadFromTheirOwnPaths() {
  constexpr std::string_view kRunningStart = "kernel: the running start\n";
  constexpr std::string_view kStartBefore = "kernel: the start before\n";
  constexpr std::string_view kNeverWritten = "kernel: never written\n";
  FakeCard card;
  card.files.emplace(prvsly::kLogFilePath, std::string(kRunningStart));
  card.files.emplace(prvsly::kOlderLogFilePath, std::string(kStartBefore));
  card.files.emplace(std::string(card::NewFilePath(prvsly::kLogFilePath).View()), std::string(kNeverWritten));
  prvsly::CardListedFileStore store;
  std::array<char, 64> bytes{};
  const prvsly::admin::ListedFileBody log = store.Open(prvsly::admin::ListedFile::kLog);
  std::size_t read = log.opened.body->Read(0, bytes);
  Check(std::string_view{bytes.data(), read} == kRunningStart, kName, "the log is the running log, not the older log beside it");
  log.opened.body->Release();
  const prvsly::admin::ListedFileBody older = store.Open(prvsly::admin::ListedFile::kOlderLog);
  read = older.opened.body->Read(0, bytes);
  Check(std::string_view{bytes.data(), read} == kStartBefore, kName, "the older log is the older log");
  older.opened.body->Release();
  card.files.erase(prvsly::kLogFilePath);
  const prvsly::admin::ListedFileBody absent = store.Open(prvsly::admin::ListedFile::kLog);
  Check(absent.opened.outcome == prvsly::admin::BodyOpen::kAbsent, kName,
        "a missing log is absent, rather than the older log or a new file");
}

void TestAdminDownloadStatesAndLeases() {
  FakeCard card;
  card.files.emplace(std::string(kPath), std::string(kNew));
  prvsly::CardListedFileStore store;
  std::array<char, 32> bytes{};
  prvsly::admin::ListedFileBody opened = store.Open(prvsly::admin::ListedFile::kSettings);
  std::size_t read = opened.opened.body->Read(0, bytes);
  Check(std::string_view{bytes.data(), read} == kNew, kName, "the store reads the destination without a backup");
  opened.opened.body->Release();
  card.files.erase(std::string(kPath));
  card.files.emplace(std::string(kNewPath), std::string(kNew));
  opened = store.Open(prvsly::admin::ListedFile::kSettings);
  read = opened.opened.body->Read(0, bytes);
  Check(std::string_view{bytes.data(), read} == kNew, kName, "and its new fallback");
  opened.opened.body->Release();
  card.files.clear();
  opened = store.Open(prvsly::admin::ListedFile::kSettings);
  Check(opened.opened.outcome == prvsly::admin::BodyOpen::kAbsent && opened.opened.body == nullptr &&
            opened.file_name == "previously.cfg",
        kName, "a file none of the three names holds is absent and the lease is free again");
  Check(store.Replace(prvsly::admin::ListedFile::kSettings, std::span<const char>{kNew}) && card.At(kPath) == kNew, kName,
        "the store's Replace uses the same whole-file writer");

  std::vector<prvsly::admin::ListedFileBody> held;
  for (std::size_t index = 0; index < prvsly::admin::kBodiesPerConnection; ++index) {
    opened = store.Open(prvsly::admin::ListedFile::kSettings);
    Check(opened.opened.outcome == prvsly::admin::BodyOpen::kOpened, kName, "each connection's body can be lent");
    held.push_back(opened);
  }
  opened = store.Open(prvsly::admin::ListedFile::kSettings);
  Check(opened.opened.outcome == prvsly::admin::BodyOpen::kBusy && opened.opened.body == nullptr, kName,
        "with every body lent the store answers busy rather than reusing one");
  for (const auto &body : held) {
    body.opened.body->Release();
  }
}

/** @brief Checks that a download names every file of the list by its own name, without the folder it is in on the card. */
void TestDownloadNamesHoldNoFolder() {
  FakeCard card;
  card.files.emplace(std::string(prvsly::admin::kDimensionRomPath), "the ROM");
  prvsly::CardListedFileStore store;
  const prvsly::admin::ListedFileBody rom = store.Open(prvsly::admin::ListedFile::kDimensionRom);
  Check(rom.opened.outcome == prvsly::admin::BodyOpen::kOpened && rom.file_name == "ND_step1_v43.BIN", kName,
        "the NeXTdimension ROM in its folder downloads under its own name");
  rom.opened.body->Release();
  card.files.clear();
  for (std::size_t index = 0; index < prvsly::admin::kListedFileCount; ++index) {
    const prvsly::admin::ListedFileBody absent = store.Open(static_cast<prvsly::admin::ListedFile>(index));
    Check(!absent.file_name.empty() && absent.file_name.find('/') == std::string_view::npos, kName, "no file of the list downloads under a name with a folder");
  }
}

void TestCardBodyOffsetsAndRereads() {
  FakeCard card;
  card.files.emplace(std::string(kPath), "0123456789");
  prvsly::CardListedFileStore store;
  const prvsly::admin::ListedFileBody opened = store.Open(prvsly::admin::ListedFile::kSettings);
  Check(opened.opened.body->Size() == 10, kName, "a card body keeps the file's size at open");
  std::array<char, 4> bytes{};
  std::size_t read = opened.opened.body->Read(4, bytes);
  Check(std::string_view{bytes.data(), read} == "4567", kName, "a read from an offset first moves there");
  read = opened.opened.body->Read(0, bytes);
  Check(std::string_view{bytes.data(), read} == "0123", kName, "and a backward read moves directly to its start");
  read = opened.opened.body->Read(2, bytes);
  Check(std::string_view{bytes.data(), read} == "2345", kName, "another offset reads the same underlying bytes");
  const std::vector<std::pair<std::size_t, std::size_t>> expected_reads{{4, 4}, {0, 4}, {2, 4}};
  Check(card.reads == expected_reads && card.seeks == std::vector<std::size_t>{4, 0, 2}, kName,
        "forward and backward reads seek directly and read no byte before their targets");
  Check(opened.opened.body->Read(10, bytes) == 0 && opened.opened.body->Read(11, bytes) == 0 &&
            opened.opened.body->Read(0, std::span<char>{}) == 0,
        kName, "the end, a point past it and an empty output read no bytes");
  opened.opened.body->Release();
}

void TestSequentialReadsStayOnTheCurrentFile() {
  FakeCard card;
  card.files.emplace(std::string(kPath), "0123456789");
  prvsly::CardListedFileStore store;
  const prvsly::admin::ListedFileBody opened = store.Open(prvsly::admin::ListedFile::kSettings);
  std::array<char, 4> bytes{};
  Check(opened.opened.body->Read(0, bytes) == 4 && opened.opened.body->Read(4, bytes) == 4 &&
            opened.opened.body->Read(8, bytes) == 2,
        kName, "three sequential pieces return their byte counts");
  const std::vector<std::pair<std::size_t, std::size_t>> expected_reads{{0, 4}, {4, 4}, {8, 2}};
  Check(card.opens == 1 && card.seeks.empty() && card.reads == expected_reads, kName,
        "sequential reads keep the current descriptor without a seek or reopen");
  opened.opened.body->Release();
}

void TestReleaseClosesAndReusesTheSameBody() {
  FakeCard card;
  card.files.emplace(std::string(kPath), "0123456789");
  prvsly::CardListedFileStore store;
  prvsly::admin::ListedFileBody opened = store.Open(prvsly::admin::ListedFile::kSettings);
  Check(s_Open.size() == 1 && card.closes == 0, kName, "an opened card body holds its file");
  opened.opened.body->Release();
  Check(card.closes == 1 && s_Open.empty() && opened.opened.body->Size() == 0, kName,
        "release closes the file and resets the body immediately");
  opened = store.Open(prvsly::admin::ListedFile::kSettings);
  std::array<char, 4> bytes{};
  const std::size_t read = opened.opened.body->Read(0, bytes);
  Check(opened.opened.outcome == prvsly::admin::BodyOpen::kOpened && std::string_view{bytes.data(), read} == "0123", kName,
        "the same slot opens and reads cleanly at once");
  opened.opened.body->Release();
  Check(card.closes == 2 && s_Open.empty(), kName, "and its second release closes the file again");
}

void TestCardBodyReadFailures() {
  FakeCard missing;
  missing.files.emplace(std::string(kPath), "0123456789");
  prvsly::CardListedFileStore missing_store;
  const prvsly::admin::ListedFileBody missing_open = missing_store.Open(prvsly::admin::ListedFile::kSettings);
  std::array<char, 4> bytes{};
  missing.files.erase(std::string(kPath));
  Check(missing_open.opened.body->Read(1, bytes) == 0, kName, "an offset read fails when its file cannot be opened again");
  missing_open.opened.body->Release();

  FakeCard during_move;
  during_move.files.emplace(std::string(kPath), "0123456789");
  prvsly::CardListedFileStore move_store;
  const prvsly::admin::ListedFileBody move_open = move_store.Open(prvsly::admin::ListedFile::kSettings);
  during_move.failures["read"] = {kBefore};
  Check(move_open.opened.body->Read(4, bytes) == 0, kName, "a read failure while moving to an offset ends the answer");
  move_open.opened.body->Release();

  FakeCard during_seek;
  during_seek.files.emplace(std::string(kPath), "0123456789");
  prvsly::CardListedFileStore seek_store;
  const prvsly::admin::ListedFileBody seek_open = seek_store.Open(prvsly::admin::ListedFile::kSettings);
  during_seek.failures["seek"] = {kBefore};
  Check(seek_open.opened.body->Read(4, bytes) == 0 && during_seek.seeks.empty(), kName,
        "a refused direct seek ends the answer without reading another byte");
  seek_open.opened.body->Release();
  Check(during_seek.closes == 1 && s_Open.empty(), kName, "the failed read releases its descriptor");

  FakeCard during_read;
  during_read.files.emplace(std::string(kPath), "0123456789");
  prvsly::CardListedFileStore read_store;
  const prvsly::admin::ListedFileBody read_open = read_store.Open(prvsly::admin::ListedFile::kSettings);
  during_read.failures["read"] = {kBefore};
  Check(read_open.opened.body->Read(0, bytes) == 0, kName, "a failure of the read itself ends the answer");
  read_open.opened.body->Release();
}

}  // namespace

int main() {
  TestSuccessfulReplacement();
  TestReplacementWithoutAnOldFile();
  TestReadPrecedence();
  TestNewRenameFailureRollsBack();
  TestFailedRollback();
  TestFailedRollbackRemoval();
  TestBackupRemovalFailure();
  TestLeftBackupIsRestoredBeforeAnotherReplacement();
  TestPowerCutAtEveryPlacementStep();
  TestPowerCutAtEveryWriteStep();
  TestIncompleteNewFileIsRemoved();
  TestConditionalReplacement();
  TestRemoval();
  TestAdminDownloadUsesTheSameRecovery();
  TestLogsAreReadFromTheirOwnPaths();
  TestAdminDownloadStatesAndLeases();
  TestDownloadNamesHoldNoFolder();
  TestCardBodyOffsetsAndRereads();
  TestSequentialReadsStayOnTheCurrentFile();
  TestReleaseClosesAndReusesTheSameBody();
  TestCardBodyReadFailures();
  return prvsly::test::Finish();
}
