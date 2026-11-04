/**
 * @file known_systems_test.cpp
 * @brief Tests the table of systems, the rule for names a request sends, and what the admin reads off the card's names (`known_systems.hpp`, `card_name.hpp`, `card_layout.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/card_name.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"

#include <array>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::FindSystem;
using prvsly::admin::IsCardName;
using prvsly::test::Check;

constexpr const char *kName = "known systems";

void TestTheTableNamesSixSystems() {
  Check(prvsly::admin::kKnownSystems.size() == 6 && FindSystem(prvsly::admin::kDefaultSystem) != nullptr, kName, "six systems, the default among them");
  const prvsly::admin::KnownSystem *system = FindSystem("nextstep-3.3");
  Check(system != nullptr && system->name == "NeXTSTEP 3.3" && system->archive_bytes == 60508875, kName, "a system is found by its identifier");
  Check(prvsly::admin::UnpackedFolderName(*system) == "Nextstep 3.3 HD Image With Previous", kName, "its archive unpacks into a folder of its name");
  Check(FindSystem("NeXTSTEP-3.3") == nullptr && FindSystem("") == nullptr && FindSystem("nextstep-3.3 ") == nullptr, kName, "any other text is no system");
  Check(prvsly::admin::kRoomBytes == 2512774400ULL, kName, "a system needs its disk and the margin");
}

void TestTheNameRule() {
  Check(IsCardName("nextstep-3.3_2.dd") && IsCardName("A") && IsCardName(std::string(prvsly::admin::kCardNameBytesMax, 'a')), kName, "letters, digits, dot, underscore and dash, up to 64");
  Check(!IsCardName("") && !IsCardName(std::string(prvsly::admin::kCardNameBytesMax + 1, 'a')), kName, "none and more than 64 are refused");
  constexpr std::array<std::string_view, 6> kBadNames{"../previously.password", "a/b", "a\\b", "with space.iso", "caf\xc3\xa9.iso", std::string_view("nul\0x", 5)};
  for (const std::string_view bad : kBadNames) {
    Check(!IsCardName(bad), kName, "a separator, a space, a byte past ASCII or a NUL is refused");
  }
}

void TestWhatTheCardsNamesSay() {
  const prvsly::admin::CopyName copy = prvsly::admin::ReadCopyName("nextstep-3.3_12.dd");
  Check(copy.system == FindSystem("nextstep-3.3") && copy.number == 12U && copy.rest == "12", kName, "a copy's name says its system and its number");
  const prvsly::admin::CopyName other = prvsly::admin::ReadCopyName("somebody's copy.dd");
  Check(other.system == nullptr && !other.number && other.identifier == "somebody's copy", kName, "a name of somebody else's says neither");
  Check(prvsly::admin::IsDiscName("Developer.ISO") && prvsly::admin::IsDiscName("tools.cdr") && !prvsly::admin::IsDiscName("notes.txt"), kName,
        "a disc is told by its suffix in any case");
  Check(prvsly::admin::PathIn("/disks", "a.dd")->View() == "/disks/a.dd" && !prvsly::admin::PathIn("/disks", std::string(300, 'a')), kName,
        "a path is the folder and the name, and none where it is too long");
}

void TestADiskIsFoundWhereEitherWayPutsIt() {
  prvsly::admin::MemoryDiskStore store;
  prvsly::next::CardFolder scratch;
  const prvsly::admin::KnownSystem &system = *FindSystem("nextstep-3.3");
  Check(!prvsly::admin::DiskOf(store, system, scratch), kName, "a system not on the card has no disk");
  store.Put("/disks/Nextstep 3.3 HD Image With Previous/readme.txt", "small");
  Check(!prvsly::admin::DiskOf(store, system, scratch), kName, "a small file in its folder is not its disk");
  store.Put("/disks/Nextstep 3.3 HD Image With Previous/NS33_2GB.dd", "disk");
  store.declared_bytes.insert_or_assign("/disks/Nextstep 3.3 HD Image With Previous/NS33_2GB.dd", prvsly::admin::kSmallestDiskBytes);
  Check(prvsly::admin::DiskOf(store, system, scratch)->View() == "/disks/Nextstep 3.3 HD Image With Previous/NS33_2GB.dd", kName, "a large file in its folder is");
  store.Put("/disks/nextstep-3.3.dd", "disk");
  Check(prvsly::admin::DiskOf(store, system, scratch)->View() == "/disks/nextstep-3.3.dd", kName, "a disk named after the system comes first");
}

}  // namespace

int main() {
  TestTheTableNamesSixSystems();
  TestTheNameRule();
  TestWhatTheCardsNamesSay();
  TestADiskIsFoundWhereEitherWayPutsIt();
  return prvsly::test::Finish();
}
