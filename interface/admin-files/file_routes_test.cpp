/**
 * @file file_routes_test.cpp
 * @brief Tests the routes that serve the interface's files (`file_routes.hpp`): which routes exist, the tag a browser holds a file by, the fields of an answer, and the protections of a document.
 *
 * Each test hands a request to the routes as the frame would, writes the
 * answer's head, and reads the source the body comes from.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-files/file_routes.hpp"
#include "interface/admin-frame/reasons.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::BuiltFile;
using prvsly::admin::FileRoutes;
using prvsly::admin::FindFile;
using prvsly::admin::Request;
using prvsly::admin::RouteAccess;
using prvsly::admin::TagsHold;
using prvsly::http::Method;
using prvsly::test::Check;

constexpr const char *kName = "file routes";
constexpr std::size_t kBodyBytes = 128;
constexpr std::size_t kHeadBytes = 2048;
constexpr std::string_view kIndexTag = "\"index-tag\"";
constexpr std::string_view kPictureTag = "\"picture-tag\"";
constexpr std::array<std::uint8_t, 6> kIndexBytes{'<', 'h', 't', 'm', 'l', '>'};
constexpr std::array<std::uint8_t, 3> kPictureBytes{0x89, 'P', 'N'};
constexpr std::array<std::uint8_t, 2> kCatalogBytes{'{', '}'};

/// The files the tests serve.
const std::array<BuiltFile, 3> kFiles{
    BuiltFile({.path = "/index.html", .content_type = "text/html; charset=utf-8", .etag = kIndexTag, .cache_control = "no-cache"}, kIndexBytes),
    BuiltFile({.path = "/parts/a.png", .content_type = "image/png", .etag = kPictureTag, .cache_control = "public, max-age=86400"}, kPictureBytes),
    BuiltFile({.path = "/lang/de.json", .content_type = "application/json; charset=utf-8", .etag = "\"catalog-tag\"", .cache_control = "no-cache"}, kCatalogBytes)};

/** @brief An answer to a request, and what it was written as. */
struct Served {
  std::array<char, kBodyBytes> body{};  ///< The answer's JSON buffer.
  std::array<char, kHeadBytes> out{};   ///< Where the head went.
  std::string head;                     ///< The bytes written, up to the blank line.
  Answer answer{body};                  ///< The answer.

  /** @brief Whether the head has a line. @param line The line without its CR LF. @return `true` if it is there whole. */
  [[nodiscard]] bool Has(std::string_view line) const { return ("\r\n" + head + "\r\n").find("\r\n" + std::string(line) + "\r\n") != std::string::npos; }

  /** @brief Whether the head has a field. @param name The field's name. @return `true` if some line starts with it. */
  [[nodiscard]] bool HasField(std::string_view name) const { return ("\r\n" + head).find("\r\n" + std::string(name) + ":") != std::string::npos; }
};

/**
 * @brief Gives a request to the routes.
 * @param routes The routes.
 * @param path The request's path.
 * @param extra More header lines, each ending in CR LF.
 * @param served What it was answered with.
 */
void Serve(FileRoutes &routes, std::string_view path, std::string_view extra, Served &served) {
  const std::string raw = "GET " + std::string(path) + " HTTP/1.1\r\nHost: localhost:8810\r\n" + std::string(extra) + "\r\n";
  prvsly::http::RequestHead head;
  Check(prvsly::http::ParseRequestHead(raw, head).state == prvsly::http::HeadState::kComplete, kName, "the test's own request is a head the parser reads");
  routes.Handle(Request{.head = &head, .body = {}, .source = 0, .now = 0.0}, served.answer);
  const std::size_t size = served.answer.Write(served.out);
  const std::string_view written(served.out.data(), size);
  served.head = std::string(written.substr(0, written.find("\r\n\r\n")));
}

void TestFindFile() {
  Check(FindFile(kFiles, "/index.html") == &kFiles.at(0), kName, "a route finds its file");
  Check(FindFile(kFiles, "/") == &kFiles.at(0), kName, "the root is the index");
  Check(FindFile(kFiles, "/parts/a.png") == &kFiles.at(1), kName, "a file in a folder");
  const std::array<std::string_view, 7> nothing{"", "/missing", "/../index.html", "/parts/%61.png", "//index.html", "/index.html/", "/INDEX.HTML"};
  for (const std::string_view path : nothing) {
    Check(FindFile(kFiles, path) == nullptr, kName, "a name that is none of the table's finds nothing, however it is written");
  }
  Check(FindFile({}, "/") == nullptr, kName, "an empty table finds nothing");
}

void TestTagsHold() {
  Check(TagsHold("\"a\"", "\"a\"") && !TagsHold("\"b\"", "\"a\""), kName, "a tag holds a file if it is the file's");
  Check(TagsHold("\"x\", \"a\" ,\"y\"", "\"a\""), kName, "also one of a list, with blanks around it");
  Check(TagsHold("W/\"a\"", "\"a\""), kName, "a weak mark does not matter");
  Check(TagsHold("*", "\"a\"") && TagsHold("\"x\", *", "\"a\""), kName, "the star holds every file");
  Check(!TagsHold("", "\"a\"") && !TagsHold(",", "\"a\"") && !TagsHold("\"a", "\"a\"") && !TagsHold("\"ab\"", "\"a\""), kName,
        "an empty list, an empty tag, half a tag and a longer tag hold nothing");
}

void TestWhichRoutesExist() {
  FileRoutes routes(kFiles);
  Check(routes.AccessOf(Method::kGet, "/") == RouteAccess::kPublic && routes.AccessOf(Method::kGet, "/lang/de.json") == RouteAccess::kPublic, kName,
        "a file of the table is open to anybody");
  Check(routes.AccessOf(Method::kGet, "/missing") == RouteAccess::kNone, kName, "a route the table lacks is none");
  Check(routes.AccessOf(Method::kPost, "/index.html") == RouteAccess::kNone, kName, "a file is no place to POST to");
}

void TestADocument() {
  FileRoutes routes(kFiles);
  Served served;
  Serve(routes, "/", {}, served);
  Check(served.head.starts_with("HTTP/1.1 200 OK\r\n") && served.Has("Content-Type: text/html; charset=utf-8") && served.Has("Content-Length: 6"), kName,
        "a document is 200 with its type and its size");
  Check(served.Has("ETag: \"index-tag\"") && served.Has("Cache-Control: no-cache"), kName, "its tag and how long it is kept");
  Check(served.HasField("Content-Security-Policy") && served.Has("Referrer-Policy: no-referrer") && served.Has("X-Content-Type-Options: nosniff"), kName,
        "it carries the policy of what it loads, the referrer policy and nosniff");
  Check(!served.HasField("Content-Security-Policy-Report-Only"), kName, "the policy is enforced, not only reported");
  Check(served.head.find("frame-ancestors 'none'") != std::string::npos && served.head.find("default-src 'none'") != std::string::npos, kName,
        "the policy allows nothing the page does not name and no framing");
  Check(served.answer.Source() == &kFiles.at(0), kName, "and the body is read from the file");
  std::array<char, 8> piece{};
  Check(served.answer.Source()->Read(0, piece) == kIndexBytes.size() && std::string_view(piece.data(), kIndexBytes.size()) == "<html>", kName, "which holds the file's bytes");
}

void TestAFileThatIsNotADocument() {
  FileRoutes routes(kFiles);
  Served served;
  Serve(routes, "/parts/a.png", {}, served);
  Check(served.Has("Content-Type: image/png") && served.Has("Cache-Control: public, max-age=86400") && served.Has("ETag: \"picture-tag\""), kName,
        "a picture is served with its type, tag and the day a browser keeps it");
  Check(!served.HasField("Content-Security-Policy") && !served.HasField("Referrer-Policy"), kName, "and without the policy of a document");
}

void TestAFileTheBrowserHolds() {
  FileRoutes routes(kFiles);
  Served same;
  Serve(routes, "/index.html", "If-None-Match: \"index-tag\"\r\n", same);
  Check(same.head.starts_with("HTTP/1.1 304 Not Modified\r\n") && same.Has("ETag: \"index-tag\"") && same.Has("Cache-Control: no-cache"), kName,
        "a browser that holds the file is told 304 with the tag and the cache control");
  Check(!same.HasField("Content-Length") && !same.HasField("Content-Type") && same.answer.Source() == nullptr && !same.HasField("Content-Security-Policy"), kName,
        "and nothing of the body");
  Served star;
  Serve(routes, "/index.html", "If-None-Match: *\r\n", star);
  Served weak;
  Serve(routes, "/index.html", "If-None-Match: W/\"index-tag\"\r\n", weak);
  Check(star.answer.Status() == 304 && weak.answer.Status() == 304, kName, "also by the star and by a weak tag");
  Served other;
  Serve(routes, "/index.html", "If-None-Match: \"old-tag\"\r\n", other);
  Check(other.answer.Status() == 200 && other.answer.Source() == &kFiles.at(0), kName, "a browser that holds another version gets the file");
  Served picture;
  Serve(routes, "/parts/a.png", "If-None-Match: \"index-tag\"\r\n", picture);
  Check(picture.answer.Status() == 200, kName, "a tag is the tag of one file");
}

void TestARouteTheTableLacks() {
  FileRoutes routes(kFiles);
  Served served;
  Serve(routes, "/missing", {}, served);
  Check(served.answer.Status() == 404 && served.answer.Reason() == prvsly::admin::kReasonNotFound, kName, "a route asked for that is none is refused as the frame does");
}

}  // namespace

void TestAFileMadeWhileTheProgramRunsKeepsWhatItIsGiven() {
  const std::string path = "/made.txt";
  const std::string content_type = "text/plain; charset=utf-8";
  const std::string tag = "\"made-tag\"";
  const std::string cache_control = "no-cache";
  const std::vector<std::uint8_t> bytes{'o', 'k'};
  const BuiltFile file({.path = path, .content_type = content_type, .etag = tag, .cache_control = cache_control}, bytes);
  Check(file.Path() == path && file.ContentType() == content_type && file.Etag() == tag && file.CacheControl() == cache_control, kName,
        "a file tells what it was made with");
  Check(file.Size() == bytes.size(), kName, "and has the bytes it was given");
}

int main() {
  TestAFileMadeWhileTheProgramRunsKeepsWhatItIsGiven();
  TestFindFile();
  TestTagsHold();
  TestWhichRoutesExist();
  TestADocument();
  TestAFileThatIsNotADocument();
  TestAFileTheBrowserHolds();
  TestARouteTheTableLacks();
  return prvsly::test::Finish();
}
