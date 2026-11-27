/**
 * @file copy_job_test.cpp
 * @brief Tests the copy of a disk (`copy_job.hpp`): a copy made and one put back, piece by piece; the byte count and the rename; the file a failed copy wrote removed; the refusals before the first byte; and the record.
 *
 * The machine is `MemoryDiskStore`, its disks a few hundred kilobytes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-disks/copy_job.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::CopyJob;
using prvsly::admin::CopyKind;
using prvsly::admin::CopyState;
using prvsly::admin::FindSystem;
using prvsly::admin::JobStarts;
using prvsly::admin::KnownSystem;
using prvsly::admin::MemoryDiskStore;
using prvsly::test::Check;

constexpr const char *kName = "copy job";
constexpr std::string_view kDiskPath = "/disks/nextstep-3.3.dd";
constexpr std::string_view kFirstCopy = "/disks/backups/nextstep-3.3_1.dd";
constexpr std::size_t kDiskBytes = prvsly::admin::kCopyPieceBytes * 9 + 123;
constexpr std::size_t kRecordBytes = 2048;
constexpr int kTicksMax = 100;
constexpr double kNow = 1000.5;

/** @brief A card with NeXTSTEP 3.3's disk on it, and a job over it. */
struct Rig {
  MemoryDiskStore store;          ///< The machine.
  CopyJob job{store};             ///< The job.
  prvsly::next::CardFolder scratch;  ///< The job's listings.
  JobStarts starts;               ///< The clock the job's starts are told by.

  /** @brief Puts the disk on the card. */
  Rig() {
    std::string disk(kDiskBytes, '\0');
    for (std::size_t index = 0; index < disk.size(); ++index) {
      disk.at(index) = static_cast<char>('a' + index % 26);
    }
    store.Put(kDiskPath, disk);
  }

  /**
   * @brief Starts a copy at `kNow`.
   * @param kind Which way it goes.
   * @param system Its system, or `nullptr`.
   * @param backup The copy to put back, for `kRestore`.
   */
  void Start(CopyKind kind, const KnownSystem *system, std::string_view backup) { job.Start(kind, system, backup, starts.Next(kNow), kNow, scratch); }

  /**
   * @brief Moves the job on until it ends, or `kTicksMax` steps have passed.
   * @return The steps it took.
   */
  int RunToTheEnd() {
    int ticks = 0;
    while (job.State() == CopyState::kRunning && ticks < kTicksMax) {
      job.Tick(kNow);
      ++ticks;
    }
    return ticks;
  }

  /**
   * @brief The job's record.
   * @return It as JSON.
   */
  [[nodiscard]] std::string Record() const {
    std::array<char, kRecordBytes> buffer{};
    prvsly::json::Writer writer(buffer);
    prvsly::admin::WriteJobRecord(writer, job.Record());
    return std::string(writer.Written());
  }
};

/**
 * @brief Whether a text holds another.
 * @param text The text.
 * @param part The other.
 * @return `true` if it does.
 */
bool Has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

void TestACopyIsMadePieceByPiece() {
  Rig rig;
  rig.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  Check(rig.job.State() == CopyState::kRunning && rig.store.files.contains(std::string(kFirstCopy) + ".new"), kName, "a copy starts by writing its unfinished file");
  Check(Has(rig.Record(), "\"finished_at\":null") && Has(rig.Record(), "\"part\":{\"done\":0,\"of\":") && Has(rig.Record(), "\"doing\":\"copying\""), kName,
        "the record says it runs and how far it is");
  rig.job.Tick(kNow);
  Check(rig.job.State() == CopyState::kRunning && rig.store.files.at(std::string(kFirstCopy) + ".new").size() == prvsly::admin::kCopyPieceBytes * prvsly::admin::kCopyPiecesPerTick,
        kName, "one step copies its pieces and no more");
  const int ticks = rig.RunToTheEnd();
  Check(rig.job.State() == CopyState::kFinished && ticks > 1, kName, "the copy ends after several steps");
  Check(rig.store.files.at(std::string(kFirstCopy)) == rig.store.files.at(std::string(kDiskPath)) && !rig.store.files.contains(std::string(kFirstCopy) + ".new"), kName,
        "the copy is the disk's bytes, under its own name, and the unfinished file is gone");
  const std::string record = rig.Record();
  Check(Has(record, "\"do\":\"back-up\"") && Has(record, "\"ok\":true") && Has(record, "\"step\":\"copy\"") && Has(record, "\"changed\":[\"copy\"]") &&
            Has(record, "\"failed\":null") && Has(record, "\"started_at\":1000"),
        kName, "the record says it went through");
  rig.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  rig.RunToTheEnd();
  Check(rig.store.files.contains("/disks/backups/nextstep-3.3_2.dd") && Has(rig.Record(), "\"started_at\":1001"), kName,
        "a second copy takes the next number, and its record a later start");
}

void TestACopyIsPutBack() {
  Rig rig;
  rig.store.Put(kFirstCopy, "the copy");
  rig.Start(CopyKind::kRestore, FindSystem("nextstep-3.3"), "nextstep-3.3_1.dd");
  rig.RunToTheEnd();
  Check(rig.store.files.at(std::string(kDiskPath)) == "the copy" && rig.store.files.contains(std::string(kFirstCopy)), kName, "the copy is written over its disk and stays");
  Check(Has(rig.Record(), "\"do\":\"restore\"") && Has(rig.Record(), "\"step\":\"put-back\"") && Has(rig.Record(), "\"ok\":true"), kName, "the record says so");
}

void TestAFailedCopyRemovesWhatItWrote() {
  Rig rig;
  rig.store.write_fails_after = prvsly::admin::kCopyPieceBytes * 3;
  rig.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  rig.RunToTheEnd();
  Check(rig.job.State() == CopyState::kFinished && !rig.store.files.contains(std::string(kFirstCopy) + ".new") && !rig.store.files.contains(std::string(kFirstCopy)), kName,
        "a copy the card stops taking leaves neither file");
  Check(Has(rig.Record(), "\"reason\":\"setup.cannot-copy\",\"name\":\"NeXTSTEP 3.3\"") && Has(rig.Record(), "\"undone\":[\"copy\"]"), kName, "the record says why and what was reversed");

  Rig closing;
  closing.store.close_fails = true;
  closing.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  closing.RunToTheEnd();
  Check(!closing.store.files.contains(std::string(kFirstCopy)) && !closing.store.files.contains(std::string(kFirstCopy) + ".new"), kName, "so does a copy whose file does not close");

  Rig short_read;
  short_read.store.declared_bytes.insert_or_assign(std::string(kDiskPath), kDiskBytes + 1);
  short_read.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  short_read.RunToTheEnd();
  Check(!short_read.store.files.contains(std::string(kFirstCopy)) && Has(short_read.Record(), "setup.cannot-copy"), kName,
        "a copy whose bytes do not come to the source's size does not take its name");

  Rig putting_back;
  putting_back.store.Put(kFirstCopy, "the copy");
  putting_back.store.write_fails_after = 2;
  putting_back.Start(CopyKind::kRestore, FindSystem("nextstep-3.3"), "nextstep-3.3_1.dd");
  putting_back.RunToTheEnd();
  Check(putting_back.store.files.at(std::string(kDiskPath)).size() == kDiskBytes && !putting_back.store.files.contains(std::string(kDiskPath) + ".new"), kName,
        "a put back that fails leaves the disk as it was");
}

void TestACopyThatCannotStartWritesNothing() {
  Rig full;
  full.store.free_bytes = kDiskBytes + prvsly::admin::kSpareBytes - 1;
  full.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  Check(full.job.State() == CopyState::kFinished && full.store.files.size() == 1, kName, "a copy that would leave less than the margin writes nothing");
  Check(Has(full.Record(), "\"reason\":\"setup.no-room\",\"name\":\"NeXTSTEP 3.3\",\"free\":") && Has(full.Record(), "\"needed\":") &&
            Has(full.Record(), "\"undone\":[],\"changed\":[]"),
        kName, "and says how much is free and needed");
  Rig room;
  room.store.free_bytes = kDiskBytes + prvsly::admin::kSpareBytes;
  room.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  Check(room.job.State() == CopyState::kRunning, kName, "exactly the margin is enough");

  Rig unnamed;
  unnamed.Start(CopyKind::kBackUp, nullptr, {});
  Check(Has(unnamed.Record(), "\"system\":null") && Has(unnamed.Record(), "setup.no-system-named"), kName, "a copy of no system names none");
  Rig absent;
  absent.Start(CopyKind::kBackUp, FindSystem("openstep-4.2"), {});
  Check(Has(absent.Record(), "\"reason\":\"setup.system-is-not-here\",\"name\":\"OPENSTEP 4.2\""), kName, "a system not on the card is not here");
  Rig running;
  running.store.slots.at(3).inserted = true;
  running.store.slots.at(3).image.Set(kDiskPath);
  running.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  Check(Has(running.Record(), "setup.machine-is-running") && running.store.files.size() == 1, kName, "a disk in one of the NeXT's drives is not copied");
  constexpr std::array<std::string_view, 4> kUnknownCopies{"nextstep-3.3_9.dd", "../nextstep-3.3.dd", "", "nextstep-3.3_1.dd.new"};
  for (const std::string_view backup : kUnknownCopies) {
    Rig unknown;
    unknown.store.Put("/disks/backups/nextstep-3.3_1.dd.new", "half");
    unknown.Start(CopyKind::kRestore, FindSystem("nextstep-3.3"), backup);
    Check(Has(unknown.Record(), "setup.no-such-copy") && unknown.store.files.at(std::string(kDiskPath)).size() == kDiskBytes, kName,
          "a copy that is not in the folder of copies is not put back");
  }
}

/**
 * @brief A disk that goes into a drive while its copy runs is neither written over by a restore nor kept as a backup, and the copy's last step waits for the emulator's answer.
 */
void TestADiskADriveTakesMeanwhileIsLeftAlone() {
  Rig restore;
  restore.store.Put(kFirstCopy, "the copy");
  restore.Start(CopyKind::kRestore, FindSystem("nextstep-3.3"), "nextstep-3.3_1.dd");
  restore.store.slots.at(2).inserted = true;
  static_cast<void>(restore.store.slots.at(2).image.Set(kDiskPath));
  restore.RunToTheEnd();
  Check(restore.store.files.at(std::string(kDiskPath)).size() == kDiskBytes && !restore.store.files.contains(std::string(kDiskPath) + ".new") &&
            Has(restore.Record(), "setup.machine-is-running") && Has(restore.Record(), "\"undone\":[\"put-back\"]"),
        kName, "a restore does not write over a disk a drive took while it copied, and says why");

  Rig backup;
  backup.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  backup.store.slots.at(0).inserted = true;
  static_cast<void>(backup.store.slots.at(0).image.Set(kDiskPath));
  backup.RunToTheEnd();
  Check(!backup.store.files.contains(std::string(kFirstCopy)) && !backup.store.files.contains(std::string(kFirstCopy) + ".new") &&
            Has(backup.Record(), "setup.machine-is-running"),
        kName, "a backup of a disk a drive took while it copied is not kept");

  constexpr int kAnswerWaits = 3;
  Rig waiting;
  waiting.store.Put(kFirstCopy, "the copy");
  waiting.store.place_waits = kAnswerWaits;
  waiting.Start(CopyKind::kRestore, FindSystem("nextstep-3.3"), "nextstep-3.3_1.dd");
  waiting.job.Tick(kNow);
  Check(waiting.job.State() == CopyState::kRunning && waiting.store.files.at(std::string(kDiskPath)).size() == kDiskBytes, kName,
        "a copy read whole runs on while the emulator's answer waits");
  const int ticks = waiting.RunToTheEnd();
  Check(waiting.job.State() == CopyState::kFinished && ticks == kAnswerWaits && waiting.store.files.at(std::string(kDiskPath)) == "the copy" &&
            Has(waiting.Record(), "\"ok\":true"),
        kName, "and it ends once the answer comes, the copy in the disk's place");
}

/**
 * @brief A placement the emulator cannot take yet is asked again at the next step, and one whose file is gone by its answer fails the copy and keeps the disk.
 */
void TestAPlacementIsAskedAgainOrFails() {
  Rig refused;
  refused.store.Put(kFirstCopy, "the copy");
  refused.store.requests_wait = true;
  refused.Start(CopyKind::kRestore, FindSystem("nextstep-3.3"), "nextstep-3.3_1.dd");
  refused.RunToTheEnd();
  Check(refused.job.State() == CopyState::kRunning && refused.store.files.at(std::string(kDiskPath)).size() == kDiskBytes, kName,
        "a copy whose placement the emulator does not take yet runs on and leaves the disk");
  refused.store.requests_wait = false;
  refused.RunToTheEnd();
  Check(refused.job.State() == CopyState::kFinished && refused.store.files.at(std::string(kDiskPath)) == "the copy" && Has(refused.Record(), "\"ok\":true"), kName,
        "and puts the copy in place once it does");

  Rig vanished;
  vanished.store.Put(kFirstCopy, "the copy");
  vanished.store.place_waits = kTicksMax;
  vanished.Start(CopyKind::kRestore, FindSystem("nextstep-3.3"), "nextstep-3.3_1.dd");
  vanished.RunToTheEnd();
  vanished.store.files.erase(std::string(kDiskPath) + ".new");
  vanished.store.place_waits = 0;
  vanished.RunToTheEnd();
  Check(vanished.job.State() == CopyState::kFinished && vanished.store.files.at(std::string(kDiskPath)).size() == kDiskBytes && Has(vanished.Record(), "setup.cannot-copy"), kName,
        "a placement that cannot move the file fails the copy and leaves the disk");
}

void TestARecordNeverEndsBeforeItStarts() {
  Rig rig;
  rig.Start(CopyKind::kBackUp, FindSystem("openstep-4.2"), {});
  rig.Start(CopyKind::kBackUp, FindSystem("openstep-4.2"), {});
  Check(Has(rig.Record(), "\"started_at\":1001") && Has(rig.Record(), "\"finished_at\":1001"), kName,
        "a copy that ends in its first moment is not recorded as ending before the start that the record moved on to");
}

void TestLeftoversAreRemoved() {
  Rig rig;
  rig.store.Put("/disks/backups/nextstep-3.0_4.dd.new", "half of an earlier copy");
  rig.store.Put("/disks/backups/openstep-4.2_1.dd", "a copy");
  rig.Start(CopyKind::kBackUp, FindSystem("nextstep-3.3"), {});
  Check(!rig.store.files.contains("/disks/backups/nextstep-3.0_4.dd.new") && rig.store.files.contains("/disks/backups/openstep-4.2_1.dd"), kName,
        "a copy starts by removing what copies cut short left, and nothing else");
}

}  // namespace

int main() {
  TestACopyIsMadePieceByPiece();
  TestACopyIsPutBack();
  TestAFailedCopyRemovesWhatItWrote();
  TestACopyThatCannotStartWritesNothing();
  TestADiskADriveTakesMeanwhileIsLeftAlone();
  TestAPlacementIsAskedAgainOrFails();
  TestARecordNeverEndsBeforeItStarts();
  TestLeftoversAreRemoved();
  return prvsly::test::Finish();
}
