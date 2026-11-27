/**
 * @file web_address_test.cpp
 * @brief Tests which texts are addresses the admin may fetch (`web_address.hpp`), and their host, port, path and request target.
 *
 * The addresses refused are those the Python admin's `test_software.py`
 * refuses as an entry's address, and those the stricter reading refuses on
 * top of them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-fetch/web_address.hpp"

#include <optional>
#include <string_view>

namespace {

using prvsly::fetch::kHttpsPort;
using prvsly::fetch::ReadWebAddress;
using prvsly::fetch::WebAddress;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "web address";

/// A port an address names: `8443`.
constexpr std::uint16_t kOtherPort = 8443;

/// The highest port: `65535`.
constexpr std::uint16_t kHighestPort = 65535;

/** @brief Checks that an address gives its host, port, path and target. */
void TestAnAddressIsReadIntoItsParts() {
  const std::optional<WebAddress> address = ReadWebAddress("https://Archive.ORG/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg?x=1#top");
  Check(address && address->host == "archive.org" && address->path == "/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg", kName,
        "an address gives its host in lowercase and its path up to the query");
  Check(address && address->port == kHttpsPort, kName, "an address without a port names HTTPS's own");
  Check(address && address->target == "/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg?x=1", kName, "the target is the path and the query, without the fragment");
  const std::optional<WebAddress> scheme = ReadWebAddress("HTTPS://example.org:8443");
  Check(scheme && scheme->host == "example.org" && scheme->path.empty() && scheme->port == kOtherPort && scheme->target == "/", kName,
        "the scheme is read in any case, a port is taken, and no path asks for /");
  const std::optional<WebAddress> query = ReadWebAddress("https://example.org?x=/y");
  Check(query && query->host == "example.org" && query->path.empty() && query->target == "/?x=/y", kName, "a query straight after the host is no path, and the target puts / before it");
  const std::optional<WebAddress> fragment = ReadWebAddress("https://example.org/a#b?c");
  Check(fragment && fragment->path == "/a" && fragment->target == "/a", kName, "everything after a fragment's # is cut");
  const std::optional<WebAddress> highest = ReadWebAddress("https://example.org:65535/");
  Check(highest && highest->port == kHighestPort, kName, "the highest port is taken");
}

/** @brief Checks that texts which are no https address with a host of its own are refused. */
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
           "https://example.org:0/x",
           "https://example.org:65536/x",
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

/** @brief Checks that a name becomes a path segment as `urllib.parse.quote()` writes it, and that the address it makes is one the admin may fetch. */
void TestANameBecomesAPathSegment() {
  using prvsly::fetch::PathSegment;
  Check(PathSegment("Nextstep 3.3 HD Image With Previous.7z") == "Nextstep%203.3%20HD%20Image%20With%20Previous.7z", kName,
        "a blank is %20, and letters, digits and dots stay");
  Check(PathSegment("a-b_c~d") == "a-b_c~d", kName, "the other unreserved characters stay");
  Check(PathSegment("a/b?c#d%e") == "a%2Fb%3Fc%23d%25e", kName, "a slash, a query, a fragment and a percent are written as bytes, uppercase");
  Check(PathSegment("\xc3\xa4") == "%C3%A4", kName, "each byte outside ASCII is written on its own");
  Check(PathSegment("").empty(), kName, "an empty name is an empty segment");
  Check(ReadWebAddress("https://archive.org/download/x/" + PathSegment("Openstep 4.2 HD Image With Previous.7z")).has_value(), kName,
        "an address made with a segment is one the admin may fetch");
}

}  // namespace

int main() {
  TestAnAddressIsReadIntoItsParts();
  TestWhatIsNoAddressIsRefused();
  TestANameBecomesAPathSegment();
  return prvsly::test::Finish();
}
