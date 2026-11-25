/**
 * @file archive_hosts_test.cpp
 * @brief Tests which hosts are archive.org (`archive_hosts.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-software/archive_hosts.hpp"

#include <string_view>

namespace {

using prvsly::admin::IsArchiveHost;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "archive hosts";

/** @brief Checks that archive.org and the hosts below it are the archive, and no other host is. */
void TestArchiveHosts() {
  Check(IsArchiveHost("archive.org") && IsArchiveHost("ia800.us.archive.org"), kName, "archive.org and the hosts below it are the archive");
  for (const std::string_view host : {"archive.org.example.com", "notarchive.org", "example.org", "org", ".archive.org.x", ""}) {
    Check(!IsArchiveHost(host), kName, "no other host is");
  }
}

}  // namespace

int main() {
  TestArchiveHosts();
  return prvsly::test::Finish();
}
