/**
 * @file release_version_test.cpp
 * @brief Tests how a release's version is read from a tag or a build, and which of two is newer (`release_version.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-update/release_version.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::NewerThan;
using prvsly::admin::ReadReleaseVersion;
using prvsly::admin::ReleaseVersion;
using prvsly::admin::VersionText;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "release version";

/**
 * @brief A version that has to read.
 * @param text Its text.
 * @return The version; `0.0.0` where it does not read, which the check beside it catches.
 */
ReleaseVersion Read(std::string_view text) { return ReadReleaseVersion(text).value_or(ReleaseVersion{}); }

/** @brief Checks the versions that read, with and without the tag's `v`. */
void TestVersionsThatRead() {
  const std::optional<ReleaseVersion> build = ReadReleaseVersion("0.2.0");
  Check(build && build->major == 0 && build->minor == 2 && build->patch == 0 && build->suffix.empty(), kName, "a build's version reads as its three numbers");
  const std::optional<ReleaseVersion> tag = ReadReleaseVersion("v0.2.1-test");
  Check(tag && tag->patch == 1 && tag->suffix == "test", kName, "a prerelease's tag reads with its suffix and without its v");
  Check(VersionText(Read("v10.20.30-rc.1")) == "10.20.30-rc.1" && VersionText(Read("1.2.3")) == "1.2.3", kName, "a version is shown without the tag's v");
}

/** @brief Checks the texts that are no version. */
void TestTextsThatAreNoVersion() {
  for (const std::string_view text : {"dev", "", "v", "1.2", "1.2.3.4", "1..3", "1.2.x", "1.2.3-", "1.2.3-a b", "-1.2.3", "1.2.3 ", "1234567890.0.0", "vv1.2.3"}) {
    Check(!ReadReleaseVersion(text).has_value(), kName, "a text of any other form is no version");
  }
  const std::string longest = "1.2.3-" + std::string(prvsly::admin::kVersionSuffixBytesMax, 'a');
  Check(ReadReleaseVersion(longest).has_value() && !ReadReleaseVersion(longest + "a").has_value(), kName, "a suffix reads up to its longest and not one byte beyond");
}

/** @brief Checks which of two versions is newer. */
void TestWhichIsNewer() {
  Check(NewerThan(Read("0.2.1"), Read("0.2.0")) && NewerThan(Read("0.10.0"), Read("0.9.9")) && NewerThan(Read("1.0.0"), Read("0.99.99")), kName,
        "the numbers decide in order, as numbers rather than as text");
  Check(!NewerThan(Read("0.2.0"), Read("0.2.0")) && !NewerThan(Read("0.1.9"), Read("0.2.0")), kName, "the same version and an older one are not newer");
  Check(NewerThan(Read("0.2.1"), Read("0.2.1-test")) && !NewerThan(Read("0.2.1-test"), Read("0.2.1")), kName, "a release is newer than its own prerelease");
  Check(NewerThan(Read("0.2.1-test"), Read("0.2.0")), kName, "a prerelease is newer than the release before it");
  Check(NewerThan(Read("0.2.1-rc.2"), Read("0.2.1-rc.1")) && !NewerThan(Read("0.2.1-rc.1"), Read("0.2.1-rc.1")), kName, "of two prereleases the later suffix is newer");
}

}  // namespace

int main() {
  TestVersionsThatRead();
  TestTextsThatAreNoVersion();
  TestWhichIsNewer();
  return prvsly::test::Finish();
}
