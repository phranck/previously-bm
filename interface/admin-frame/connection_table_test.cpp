/**
 * @file connection_table_test.cpp
 * @brief Tests which connections the admin keeps (`connection_table.hpp`): the share of a source, a new connection that is busy until it waits, the slot of the connection idle the longest, and slots that are freed.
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
/// The connections Chromium and Firefox open to one host for a page load, all at once: `6`.
constexpr unsigned kBrowserConnectionsPerHost = 6;

/** @brief The address of the nth client. @param number Which one. @return Its address. */
SourceAddress Client(std::size_t number) { return kFirstSource + static_cast<SourceAddress>(number); }

/** @brief Fills the table with one connection from each of `kConnectionSlots` clients, all busy as they arrive. @param table The table. */
void FillWithDistinctClients(ConnectionTable &table) {
  for (std::size_t number = 0; number < kConnectionSlots; ++number) {
    const Admission admission = table.Admit(Client(number));
    Check(admission.kind == AdmissionKind::kAdmitted && admission.slot == number, kName, "a connection takes the first free slot");
  }
}

void TestASourceHoldsItsShareOnly() {
  ConnectionTable table;
  Check(table.Admit(Client(1)).slot == 0, kName, "a connection of another source takes the first slot");
  table.SetIdle(0, true, kStart - 50.0);
  for (unsigned held = 0; held < kConnectionsPerSource; ++held) {
    const Admission admission = table.Admit(Client(0));
    Check(admission.kind == AdmissionKind::kAdmitted, kName, "a source is admitted up to its share");
    table.SetIdle(admission.slot, true, kStart + static_cast<double>(held));
  }
  Check(table.HeldBy(Client(0)) == kConnectionsPerSource, kName, "it holds as many slots as it was admitted");
  const Admission more = table.Admit(Client(0));
  Check(more.kind == AdmissionKind::kReplaced && more.slot == 1 && table.HeldBy(Client(0)) == kConnectionsPerSource && table.HeldBy(Client(1)) == 1, kName,
        "one more from it takes the slot of its own connection idle the longest, though slots are free and another source has waited longer");
  Check(table.HeldBy(Client(2)) == 0, kName, "each source is counted for itself");
}

void TestASourceWithBusyConnectionsIsRefused() {
  ConnectionTable table;
  for (unsigned held = 0; held < kConnectionsPerSource; ++held) {
    (void)table.Admit(Client(0));
  }
  Check(table.Admit(Client(0)).kind == AdmissionKind::kRefused, kName, "a source whose connections are all busy is refused");
  table.SetIdle(2, true, kStart + 2.0);
  const Admission admission = table.Admit(Client(0));
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 2, kName, "and is served again once one of them waits");
}

void TestAPageLoadKeepsEveryConnection() {
  ConnectionTable table;
  for (std::size_t number = 0; number < kBrowserConnectionsPerHost; ++number) {
    const Admission admission = table.Admit(Client(0));
    Check(admission.kind == AdmissionKind::kAdmitted && admission.slot == number, kName, "every connection a browser opens at once keeps a slot of its own");
  }
  Check(table.HeldBy(Client(0)) == kBrowserConnectionsPerHost, kName, "and none of them gave way to another before it was read");
}

void TestAFreedSlotIsUsedAgain() {
  ConnectionTable table;
  for (unsigned held = 0; held < kConnectionsPerSource; ++held) {
    (void)table.Admit(Client(0));
  }
  table.Release(1);
  Check(table.HeldBy(Client(0)) == kConnectionsPerSource - 1, kName, "a released slot no longer counts for its source");
  const Admission again = table.Admit(Client(0));
  Check(again.kind == AdmissionKind::kAdmitted && again.slot == 1, kName, "and is the first one used again");
  table.Release(1);
  table.Release(1);
  Check(table.HeldBy(Client(0)) == kConnectionsPerSource - 1, kName, "releasing a free slot changes nothing");
}

void TestTheIdlestGivesWayWhenFull() {
  ConnectionTable table;
  FillWithDistinctClients(table);
  table.SetIdle(5, true, kStart + 1.0);
  table.SetIdle(3, true, kStart + 2.0);
  table.SetIdle(9, true, kStart + 3.0);
  const Admission admission = table.Admit(Client(kConnectionSlots));
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 5, kName, "a full table gives the new connection the slot idle the longest");
  Check(table.HeldBy(Client(5)) == 0 && table.HeldBy(Client(kConnectionSlots)) == 1, kName, "whose source loses it");
}

void TestAFreshConnectionIsBusyUntilItWaits() {
  ConnectionTable table;
  FillWithDistinctClients(table);
  Check(table.Admit(Client(kConnectionSlots)).kind == AdmissionKind::kRefused, kName, "a connection whose request was not read yet never gives way");
  table.SetIdle(3, true, kStart + 2.0);
  const Admission admission = table.Admit(Client(kConnectionSlots));
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 3, kName, "it gives way once the server found it waiting");
  Check(table.Admit(Client(kConnectionSlots + 1)).kind == AdmissionKind::kRefused, kName, "and one that took the slot of another is busy as well");
}

void TestABusyConnectionIsNeverReplaced() {
  ConnectionTable table;
  FillWithDistinctClients(table);
  for (std::size_t slot = 0; slot < kConnectionSlots; ++slot) {
    table.SetIdle(slot, true, kStart + 1.0);
    table.SetIdle(slot, false, kStart + 2.0);
  }
  Check(table.Admit(Client(kConnectionSlots)).kind == AdmissionKind::kRefused, kName, "a full table with every connection busy with a request refuses the new one");
  table.SetIdle(7, true, kStart + 3.0);
  const Admission admission = table.Admit(Client(kConnectionSlots));
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 7, kName, "and takes the slot of the one that turns idle");
}

void TestIdleRunsFromTheTurn() {
  ConnectionTable table;
  FillWithDistinctClients(table);
  table.SetIdle(4, true, kStart + 20.0);
  table.SetIdle(2, true, kStart + 10.0);
  table.SetIdle(2, true, kStart + 30.0);
  const Admission admission = table.Admit(Client(kConnectionSlots));
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 2, kName, "a connection is idle since it began to wait, and saying so again does not start the time over");
}

void TestAConnectionInAFreedSlotIsIdleFromItsWait() {
  ConnectionTable table;
  FillWithDistinctClients(table);
  for (std::size_t slot = 0; slot < kConnectionSlots; ++slot) {
    table.SetIdle(slot, true, kStart + 1.0);
  }
  table.Release(0);
  Check(table.HeldBy(0) == 0, kName, "a free slot belongs to no source, not even the address zero");
  Check(table.Admit(Client(kConnectionSlots)).slot == 0, kName, "a freed slot is used again");
  table.SetIdle(0, true, kStart + 60.0);
  const Admission admission = table.Admit(Client(kConnectionSlots + 1));
  Check(admission.kind == AdmissionKind::kReplaced && admission.slot == 1, kName, "and its connection is idle only since it began to wait");
}

}  // namespace

int main() {
  TestASourceHoldsItsShareOnly();
  TestASourceWithBusyConnectionsIsRefused();
  TestAPageLoadKeepsEveryConnection();
  TestAFreedSlotIsUsedAgain();
  TestTheIdlestGivesWayWhenFull();
  TestAFreshConnectionIsBusyUntilItWaits();
  TestABusyConnectionIsNeverReplaced();
  TestIdleRunsFromTheTurn();
  TestAConnectionInAFreedSlotIsIdleFromItsWait();
  return prvsly::test::Finish();
}
