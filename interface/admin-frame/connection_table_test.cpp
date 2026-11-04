/**
 * @file connection_table_test.cpp
 * @brief Tests which connections the admin keeps (`connection_table.hpp`): the share of a source, the slot of the connection idle the longest, and slots that are freed.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/connection_table.hpp"

#include <cstddef>

namespace {

using prvsly::admin::Admission;
using prvsly::admin::AdmissionKind;
using prvsly::admin::ConnectionTable;
using prvsly::admin::kConnectionSlots;
using prvsly::admin::kConnectionsPerSource;
using prvsly::admin::SourceAddress;
using prvsly::test::Check;

constexpr const char *kName = "connection table";
constexpr SourceAddress kFirstSource = 0x0a000001;
constexpr double kStart = 100.0;

/** @brief The address of the nth client. @param number Which one. @return Its address. */
SourceAddress Client(std::size_t number) { return kFirstSource + static_cast<SourceAddress>(number); }

/** @brief Fills the table with one connection from each of `kConnectionSlots` clients. @param table The table. @param now The time they all arrive. */
void FillWithDistinctClients(ConnectionTable &table, double now) {
  for (std::size_t number = 0; number < kConnectionSlots; ++number) {
    const Admission admission = table.Admit(Client(number), now);
    Check(admission.kind == AdmissionKind::kAdmitted && admission.slot == number, kName, "a connection takes the first free slot");
  }
}

void TestASourceHoldsItsShareOnly() {
  ConnectionTable table;
  Check(table.Admit(Client(1), kStart - 50.0).slot == 0, kName, "a connection of another source has waited longest");
  for (unsigned held = 0; held < kConnectionsPerSource; ++held) {
    Check(table.Admit(Client(0), kStart + static_cast<double>(held)).kind == AdmissionKind::kAdmitted, kName, "a source is admitted up to its share");
  }
  Check(table.HeldBy(Client(0)) == kConnectionsPerSource, kName, "it holds as many slots as it was admitted");
  const Admission more = table.Admit(Client(0), kStart + 10.0);
  Check(more.kind == AdmissionKind::kReplaced && more.slot == 1 && table.HeldBy(Client(0)) == kConnectionsPerSource && table.HeldBy(Client(1)) == 1, kName,
        "one more from it takes the slot of its own connection idle the longest, though slots are free and another source has waited longer");
  Check(table.HeldBy(Client(2)) == 0, kName, "each source is counted for itself");
}

void TestASourceWithBusyConnectionsIsRefused() {
  ConnectionTable table;
  for (unsigned held = 0; held < kConnectionsPerSource; ++held) {
    const Admission admission = table.Admit(Client(0), kStart);
    table.SetIdle(admission.slot, false, kStart);
  }
  Check(table.Admit(Client(0), kStart + 1.0).kind == AdmissionKind::kRefused, kName, "a source whose connections are all busy is refused");
  table.SetIdle(2, true, kStart + 2.0);
  const Admission admission = table.Admit(Client(0), kStart + 3.0);
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 2, kName, "and is served again once one of them waits");
}

void TestAFreedSlotIsUsedAgain() {
  ConnectionTable table;
  for (unsigned held = 0; held < kConnectionsPerSource; ++held) {
    (void)table.Admit(Client(0), kStart);
  }
  table.Release(1);
  Check(table.HeldBy(Client(0)) == kConnectionsPerSource - 1, kName, "a released slot no longer counts for its source");
  const Admission again = table.Admit(Client(0), kStart);
  Check(again.kind == AdmissionKind::kAdmitted && again.slot == 1, kName, "and is the first one used again");
  table.Release(1);
  table.Release(1);
  Check(table.HeldBy(Client(0)) == kConnectionsPerSource - 1, kName, "releasing a free slot changes nothing");
}

void TestTheIdlestGivesWayWhenFull() {
  ConnectionTable table;
  FillWithDistinctClients(table, kStart);
  for (std::size_t slot = 0; slot < kConnectionSlots; ++slot) {
    table.SetIdle(slot, false, kStart + 1.0);
  }
  table.SetIdle(5, true, kStart + 1.0);
  table.SetIdle(3, true, kStart + 2.0);
  table.SetIdle(9, true, kStart + 3.0);
  const Admission admission = table.Admit(Client(kConnectionSlots), kStart + 4.0);
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 5, kName, "a full table gives the new connection the slot idle the longest");
  Check(table.HeldBy(Client(5)) == 0 && table.HeldBy(Client(kConnectionSlots)) == 1, kName, "whose source loses it");
}

void TestABusyConnectionIsNeverReplaced() {
  ConnectionTable table;
  FillWithDistinctClients(table, kStart);
  for (std::size_t slot = 0; slot < kConnectionSlots; ++slot) {
    table.SetIdle(slot, false, kStart + 1.0);
  }
  Check(table.Admit(Client(kConnectionSlots), kStart + 2.0).kind == AdmissionKind::kRefused, kName, "a full table with every connection busy refuses the new one");
  table.SetIdle(7, true, kStart + 3.0);
  const Admission admission = table.Admit(Client(kConnectionSlots), kStart + 4.0);
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 7, kName, "and takes the slot of the one that turns idle");
}

void TestIdleRunsFromTheTurn() {
  ConnectionTable table;
  FillWithDistinctClients(table, kStart);
  for (std::size_t slot = 0; slot < kConnectionSlots; ++slot) {
    table.SetIdle(slot, false, kStart + 1.0);
  }
  table.SetIdle(4, true, kStart + 20.0);
  table.SetIdle(2, true, kStart + 10.0);
  table.SetIdle(2, true, kStart + 30.0);
  const Admission admission = table.Admit(Client(kConnectionSlots), kStart + 40.0);
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 2, kName, "a connection is idle since it began to wait, and saying so again does not start the time over");
}

void TestAFreshConnectionIsIdle() {
  ConnectionTable table;
  FillWithDistinctClients(table, kStart);
  for (std::size_t newcomer = 0; newcomer < kConnectionSlots; ++newcomer) {
    const Admission admission = table.Admit(Client(kConnectionSlots + newcomer), kStart + 1.0 + static_cast<double>(newcomer));
    Check(admission.kind == AdmissionKind::kReplaced && admission.slot == newcomer, kName, "every connection counts as idle from the moment it arrives");
  }
  const Admission again = table.Admit(Client(2 * kConnectionSlots), kStart + 100.0);
  Check(again.kind == AdmissionKind::kReplaced && again.slot == 0, kName, "also one that took the slot of another");
}

void TestAConnectionInAFreedSlotIsIdleFromItsArrival() {
  ConnectionTable table;
  FillWithDistinctClients(table, kStart);
  table.Release(0);
  Check(table.HeldBy(0) == 0, kName, "a free slot belongs to no source, not even the address zero");
  Check(table.Admit(Client(kConnectionSlots), kStart + 50.0).slot == 0, kName, "a freed slot is used again");
  const Admission admission = table.Admit(Client(kConnectionSlots + 1), kStart + 60.0);
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 1, kName, "and its connection is idle only since it arrived");
}

}  // namespace

int main() {
  TestASourceHoldsItsShareOnly();
  TestASourceWithBusyConnectionsIsRefused();
  TestAFreedSlotIsUsedAgain();
  TestTheIdlestGivesWayWhenFull();
  TestABusyConnectionIsNeverReplaced();
  TestIdleRunsFromTheTurn();
  TestAFreshConnectionIsIdle();
  TestAConnectionInAFreedSlotIsIdleFromItsArrival();
  return prvsly::test::Finish();
}
