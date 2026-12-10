/**
 * @file release_list_test.cpp
 * @brief Tests how GitHub's list of releases is read (`release_list.hpp`): with GitHub's own answer about `phranck/previously-bm`, kept whole in `testdata/releases.json` as it stood on 10 December 2026, and with lists made for each rule.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/testing/file_text.hpp"
#include "interface/admin-update/release_list.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::kReleaseNotesBytesMax;
using prvsly::admin::ReadReleaseList;
using prvsly::admin::Release;
using prvsly::admin::ReleaseAddress;
using prvsly::admin::ReleaseReading;
using prvsly::admin::VersionText;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "release list";

/// GitHub's answer about the releases of `phranck/previously-bm`, which held release 0.2.0 alone.
constexpr const char *kGitHubPath = "interface/admin-update/testdata/releases.json";

/// The Pi 5's kernel, the board the checks read the list for.
constexpr std::string_view kKernel = "previously-pi5.img";

/// Where a file of a made release is downloaded from, before its tag and name.
constexpr std::string_view kDownloadPrefix = "https://github.com/phranck/previously-bm/releases/download/";

/**
 * @brief One file of a made release, as GitHub lists it.
 * @param name Its name.
 * @param size Its bytes.
 * @param address Where it is downloaded from.
 * @return The file as JSON.
 */
std::string Asset(std::string_view name, std::string_view size, std::string_view address) {
  return R"({"name":")" + std::string{name} + R"(","size":)" + std::string{size} + R"(,"browser_download_url":")" + std::string{address} + R"("})";
}

/**
 * @brief The three files an install needs, of a made release.
 * @param tag The release's tag.
 * @return The kernel of 1000 bytes, `SHA256SUMS` of 170 and its signature of 71, as JSON without the brackets.
 */
std::string InstallFiles(std::string_view tag) {
  const std::string folder = std::string{kDownloadPrefix} + std::string{tag} + "/";
  return Asset(kKernel, "1000", folder + std::string{kKernel}) + "," + Asset("SHA256SUMS", "170", folder + "SHA256SUMS") + "," +
         Asset("SHA256SUMS.sig", "71", folder + "SHA256SUMS.sig");
}

/**
 * @brief One made release, as GitHub lists it.
 * @param tag Its tag.
 * @param flags What stands before its tag, such as `"draft":true,`; empty for a published release.
 * @param assets Its files, as JSON without the brackets.
 * @return The release as JSON.
 */
std::string ReleaseJson(std::string_view tag, std::string_view flags, const std::string &assets) {
  return "{" + std::string{flags} + R"("tag_name":")" + std::string{tag} + R"(","body":"Notes of )" + std::string{tag} + R"(.","assets":[)" + assets + "]}";
}

/**
 * @brief The versions of a list, in order.
 * @param releases The list.
 * @return Each one's text.
 */
std::vector<std::string> VersionsOf(const std::vector<Release> &releases) {
  std::vector<std::string> versions{};
  for (const Release &release : releases) {
    versions.push_back(VersionText(release.version));
  }
  return versions;
}

/** @brief Checks GitHub's own answer: release 0.2.0, with the Pi 5's kernel, its list of digests and their signature. */
void TestGitHubsAnswer() {
  const std::string body = prvsly::test::FileText(kGitHubPath);
  const std::optional<std::vector<Release>> releases = ReadReleaseList(body, ReleaseReading{.kernel_name = kKernel});
  Check(releases && releases->size() == 1 && VersionText(releases->front().version) == "0.2.0" && !releases->front().prerelease, kName, "GitHub's answer reads as release 0.2.0");
  if (!releases || releases->empty()) {
    return;
  }
  const Release &release = releases->front();
  Check(release.kernel && release.sums && release.signature && release.kernel->size == 14120344 && release.sums->size == 170 && release.signature->size == 71, kName,
        "with this board's kernel, SHA256SUMS and the signature, each of the size GitHub states");
  Check(release.kernel->address == "https://github.com/phranck/previously-bm/releases/download/v0.2.0/previously-pi5.img", kName, "the kernel is downloaded from where GitHub says");
  Check(release.notes.starts_with("This is the first release of Previously on bare metal."), kName, "its notes are kept");
  const std::optional<std::vector<Release>> pi4 = ReadReleaseList(body, ReleaseReading{.kernel_name = "previously-pi4.img"});
  Check(pi4 && pi4->front().kernel && pi4->front().kernel->size == 14121376, kName, "a Pi 4 finds its own kernel in the same release");
}

/** @brief Checks which releases count: drafts never, prereleases on a test build only, and only tags that name a version. */
void TestWhichReleasesCount() {
  const std::string list = "[" + ReleaseJson("v0.3.0", R"("draft":true,)", InstallFiles("v0.3.0")) + "," + ReleaseJson("v0.2.1-test", R"("prerelease":true,)", InstallFiles("v0.2.1-test")) +
                           "," + ReleaseJson("nightly", "", InstallFiles("nightly")) + "," + ReleaseJson("0.1.9", "", InstallFiles("0.1.9")) + "," +
                           ReleaseJson("v0.2.0", R"("draft":false,"prerelease":false,)", InstallFiles("v0.2.0")) + "]";
  const std::optional<std::vector<Release>> release_build = ReadReleaseList(list, ReleaseReading{.kernel_name = kKernel});
  Check(release_build && VersionsOf(*release_build) == std::vector<std::string>{"0.2.0"}, kName, "a release build reads neither a draft, a prerelease, nor a tag without v and a version");
  const std::optional<std::vector<Release>> test_build = ReadReleaseList(list, ReleaseReading{.kernel_name = kKernel, .prereleases = true});
  Check(test_build && VersionsOf(*test_build) == std::vector<std::string>{"0.2.1-test", "0.2.0"} && test_build->front().prerelease, kName,
        "a test build reads the prerelease too, newest first, and never the draft");
}

/** @brief Checks that the list is ordered by version, whatever order GitHub gives. */
void TestNewestFirst() {
  const std::string list = "[" + ReleaseJson("v0.2.0", "", "") + "," + ReleaseJson("v0.10.0", "", "") + "," + ReleaseJson("v0.10.0-rc", R"("prerelease":true,)", "") + "," +
                           ReleaseJson("v0.9.1", "", "") + "]";
  const std::optional<std::vector<Release>> releases = ReadReleaseList(list, ReleaseReading{.kernel_name = kKernel, .prereleases = true});
  Check(releases && VersionsOf(*releases) == std::vector<std::string>{"0.10.0", "0.10.0-rc", "0.9.1", "0.2.0"}, kName,
        "releases come newest version first, a release before its own prerelease");
  Check(releases && !releases->front().kernel && !releases->front().sums && !releases->front().signature, kName, "a release without the files is read, and offers nothing to install");
}

/** @brief Checks that a file whose address or size fails its check counts as missing. */
void TestFilesThatFailTheirCheck() {
  const std::string tag = "v0.3.0";
  const std::string folder = std::string{kDownloadPrefix} + tag + "/";
  const std::vector<std::string> kernels{
      Asset(kKernel, "1000", "https://example.com/previously-pi5.img"),            // another host
      Asset(kKernel, "1000", "http://github.com/x/previously-pi5.img"),            // no https
      Asset(kKernel, "1000", "https://github.com.example.com/previously-pi5.img"),  // a host that only starts like GitHub's
      Asset(kKernel, "0", folder + std::string{kKernel}),                           // empty
      Asset(kKernel, "33554433", folder + std::string{kKernel}),                    // larger than a kernel may be
      Asset(kKernel, "\"1000\"", folder + std::string{kKernel}),                    // a size as text
  };
  for (const std::string &kernel : kernels) {
    const std::string list = "[" + ReleaseJson(tag, "", kernel + "," + Asset("SHA256SUMS", "170", folder + "SHA256SUMS") + "," + Asset("SHA256SUMS.sig", "71", folder + "SHA256SUMS.sig")) + "]";
    const std::optional<std::vector<Release>> releases = ReadReleaseList(list, ReleaseReading{.kernel_name = kKernel});
    Check(releases && releases->size() == 1 && !releases->front().kernel && releases->front().sums && releases->front().signature, kName,
          "a kernel from another host, without https, empty or too large counts as missing, and the release offers nothing to install");
  }
  const std::string too_large_sums = "[" + ReleaseJson(tag, "", Asset("SHA256SUMS", "4097", folder + "SHA256SUMS")) + "]";
  Check(!ReadReleaseList(too_large_sums, ReleaseReading{.kernel_name = kKernel})->front().sums, kName, "a SHA256SUMS larger than one can be counts as missing");
  Check(ReleaseAddress("https://release-assets.githubusercontent.com/github-production-release-asset/1?sp=r") && ReleaseAddress("https://api.github.com/x") &&
            !ReleaseAddress("https://githubusercontent.com.example.com/x") && !ReleaseAddress("https://gist.github.com/x"),
        kName, "GitHub's API, github.com and the hosts below githubusercontent.com are allowed, and nothing else");
}

/** @brief Checks answers that are no list, and notes that are too long. */
void TestAnswersThatAreNoList() {
  for (const std::string_view body : {"", "{}", R"({"message":"API rate limit exceeded"})", "[", "null"}) {
    Check(!ReadReleaseList(body, ReleaseReading{.kernel_name = kKernel}).has_value(), kName, "an answer that is no JSON array is no list");
  }
  const std::optional<std::vector<Release>> empty = ReadReleaseList("[]", ReleaseReading{.kernel_name = kKernel});
  Check(empty && empty->empty(), kName, "an empty array is a list of no releases");
  // A character of two bytes across the limit, so the cut has to step back to its start.
  const std::string notes = std::string(kReleaseNotesBytesMax - 1, 'a') + "\xC3\xA4" + "tail";
  const std::string list = R"([{"tag_name":"v1.0.0","body":")" + notes + R"("}])";
  const std::optional<std::vector<Release>> releases = ReadReleaseList(list, ReleaseReading{.kernel_name = kKernel});
  Check(releases && releases->front().notes == std::string(kReleaseNotesBytesMax - 1, 'a'), kName, "notes longer than the limit are cut at the start of a character");
}

}  // namespace

int main() {
  TestGitHubsAnswer();
  TestWhichReleasesCount();
  TestNewestFirst();
  TestFilesThatFailTheirCheck();
  TestAnswersThatAreNoList();
  return prvsly::test::Finish();
}
