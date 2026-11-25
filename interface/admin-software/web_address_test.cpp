/**
 * @file web_address_test.cpp
 * @brief Tests which texts are addresses the admin may download from (`web_address.hpp`), and which hosts are archive.org.
 *
 * The addresses refused are those the Python admin's `test_software.py`
 * refuses as an entry's address, and those the stricter reading refuses on
 * top of them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-software/web_address.hpp"

#include <optional>
#include <string_view>

namespace {

using prvsly::admin::IsArchiveHost;
using prvsly::admin::ReadWebAddress;
using prvsly::admin::WebAddress;
using prvsly::test::Check;

constexpr const char *kName = "web address";

void TestAnAddressIsReadIntoItsHostAndPath() {
  const std::optional<WebAddress> address = ReadWebAddress("https://Archive.ORG/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg?x=1#top");
  Check(address && address->host == "archive.org" && address->path == "/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg", kName,
        "an address gives its host in lowercase and its path up to the query");
  const std::optional<WebAddress> scheme = ReadWebAddress("HTTPS://example.org:8443");
  Check(scheme && scheme->host == "example.org" && scheme->path.empty(), kName, "the scheme is read in any case, and a port and no path are taken");
  const std::optional<WebAddress> query = ReadWebAddress("https://example.org?x=/y");
  Check(query && query->host == "example.org" && query->path.empty(), kName, "a query straight after the host is no path");
}

void TestWhatIsNoAddressIsRefused() {
  for (const std::string_view text : {
           "http://archive.org/download/x/y.iso",
           "https://user:secret@archive.org/download/x/y.iso",
           "https://user@archive.org/x",
           "https://192.168.1.10/y.iso",
           "https://10.0.0.1/x",
           "https://[::1]/y.iso",
           "https://",
           "https:///x",
           "https://example.org:/x",
           "https://example.org:123456/x",
           "https://example.org:8a/x",
           "https://exa_mple.org/x",
           "https://example.org/a b",
           "https://example.org/\x7f",
           "https://example.org/\xc3\xa4",
           "ftp://example.org/x",
           "archive.org/x",
           "",
       }) {
    Check(!ReadWebAddress(text).has_value(), kName, "a text that is no https address with a host of its own is refused");
  }
}

void TestArchiveHosts() {
  Check(IsArchiveHost("archive.org") && IsArchiveHost("ia800.us.archive.org"), kName, "archive.org and the hosts below it are the archive");
  for (const std::string_view host : {"archive.org.example.com", "notarchive.org", "example.org", "org", ""}) {
    Check(!IsArchiveHost(host), kName, "no other host is");
  }
}

}  // namespace

int main() {
  TestAnAddressIsReadIntoItsHostAndPath();
  TestWhatIsNoAddressIsRefused();
  TestArchiveHosts();
  return prvsly::test::Finish();
}
