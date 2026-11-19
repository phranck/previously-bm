/**
 * @file p157_routes.cpp
 * @brief The measurement routes of #157: see `p157_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-test/p157_routes.hpp"

#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-http/request_head.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace prvsly {

namespace {

/// The make route: `POST`.
constexpr std::string_view kPathCreate = "/api/test/p157-image/create";
/// The remove route: `POST`.
constexpr std::string_view kPathRemove = "/api/test/p157-image/remove";
/// The blocks route: `GET`.
constexpr std::string_view kPathBlocks = "/api/test/p157-image/blocks";
/// The folder the image lies in: `"/disks"`.
constexpr std::string_view kDisksPath = "/disks";
/// The image's bytes, from its blocks.
constexpr std::uint64_t kImageBytes = kP157ImageBlocks * kP157BlockBytes;
/// The image's last block: `kP157ImageBlocks` less one.
constexpr std::uint64_t kLastBlock = kP157ImageBlocks - 1;
/// The bytes of a KB as `card::Space` counts them: `1024`.
constexpr std::uint64_t kBytesPerKb = 1024;
/// What the card keeps free beside the image: `1048576` KB, 1 GiB.
constexpr std::uint64_t kSpareKb = 1048576;
/// The blocks the blocks route reports, in its order.
constexpr std::array<std::uint64_t, 4> kReportedBlocks{0, kP157CopyBlock, kP157HighBlock, kLastBlock};
/// The name the log's lines of these routes carry: `"p157"`.
constexpr const char *kLogSource = "p157";
/// The reason of an image that could not be made: answered `503`.
constexpr std::string_view kReasonNotMade = "p157.image-not-made";
/// The reason of an image that stays after its removal: answered `503`.
constexpr std::string_view kReasonNotRemoved = "p157.image-not-removed";
/// The reason of an image whose blocks cannot be read: answered `503`.
constexpr std::string_view kReasonUnreadable = "p157.image-unreadable";
/// The key of the blocks' list in the blocks route's answer.
constexpr std::string_view kKeyBlocks = "blocks";
/// The key of a block's number.
constexpr std::string_view kKeyBlock = "block";
/// The key of a block's first byte, as a number from `0` to `255`.
constexpr std::string_view kKeyFirst = "first";
/// The key of whether every byte of a block is its first.
constexpr std::string_view kKeyUniform = "uniform";

/** @brief One block of the image as the card holds it. */
struct BlockRead {
  bool read = false;          ///< Whether the whole block came; `false` by default.
  unsigned char first = 0;    ///< Its first byte; `0` by default.
  bool uniform = false;       ///< Whether every byte is `first`; `false` by default.
};

/**
 * @brief Writes one whole block of one byte.
 * @param file The image, open for writing.
 * @param block The block's number.
 * @param byte The byte, repeated through the block.
 * @return `true` once the seek and the whole write worked.
 */
bool WriteBlock(card::File &file, std::uint64_t block, char byte) {
  std::array<char, kP157BlockBytes> bytes{};
  bytes.fill(byte);
  return file.Seek(block * kP157BlockBytes) == card::Result::Ok && file.Write(bytes) == card::Result::Ok;
}

/**
 * @brief Makes the image, with its three known blocks, and checks its size and the space left.
 *
 * FatFs grows the file to the last block's end when the seek goes there, which
 * builds a chain of clusters over 2 GiB and takes minutes. The free space
 * before and after goes to the log.
 *
 * @return `true` with the whole image on the card and `kSpareKb` left free; an attempt that fails is removed.
 */
bool CreateImage() {
  card::Space before{};
  if (card::Stat(kP157ImagePath, nullptr) != card::Result::NotFound || card::MakeFolder(kDisksPath) != card::Result::Ok ||
      card::FreeSpace(before) != card::Result::Ok || before.free_kb < kImageBytes / kBytesPerKb + kSpareKb) {
    return false;
  }
  card::File file;
  const bool written = file.Open(kP157ImagePath, card::Mode::Write) == card::Result::Ok && WriteBlock(file, 0, kP157FirstByte) &&
                       WriteBlock(file, kP157HighBlock, kP157HighByte) && WriteBlock(file, kLastBlock, kP157LastByte);
  const bool synced = written && file.Sync() == card::Result::Ok && file.Size() == kImageBytes;
  const bool closed = file.Close() == card::Result::Ok;
  card::Space after{};
  if (synced && closed && card::FreeSpace(after) == card::Result::Ok && after.free_kb >= kSpareKb) {
    LogLine(kLogSource, LogNotice) << "image made, free KB before " << before.free_kb << " after " << after.free_kb;
    return true;
  }
  static_cast<void>(card::Remove(kP157ImagePath));
  return false;
}

/**
 * @brief Removes the image.
 * @return `true` once no image lies at `kP157ImagePath`.
 */
bool RemoveImage() {
  const card::Result removed = card::Remove(kP157ImagePath);
  return (removed == card::Result::Ok || removed == card::Result::NotFound) && card::Stat(kP157ImagePath, nullptr) == card::Result::NotFound;
}

/**
 * @brief Reads one block of the image.
 * @param file The image, open for reading.
 * @param block The block's number.
 * @return What it holds; `read` is `false` where the seek or the read failed or fell short.
 */
BlockRead ReadBlock(card::File &file, std::uint64_t block) {
  std::array<char, kP157BlockBytes> bytes{};
  std::size_t count = 0;
  if (file.Seek(block * kP157BlockBytes) != card::Result::Ok || file.Read(bytes, count) != card::Result::Ok || count != bytes.size()) {
    return {};
  }
  const char first = bytes.front();
  return {.read = true,
          .first = static_cast<unsigned char>(first),
          .uniform = std::ranges::all_of(bytes, [first](char byte) { return byte == first; })};
}

/**
 * @brief Answers the blocks route.
 * @param answer Where the blocks go, in the order of `kReportedBlocks`, or `503` with `kReasonUnreadable`.
 */
void ShowBlocks(admin::Answer &answer) {
  card::File file;
  if (file.Open(kP157ImagePath, card::Mode::Read) != card::Result::Ok) {
    answer.Refuse(http::kStatusUnavailable, kReasonUnreadable);
    return;
  }
  std::array<BlockRead, kReportedBlocks.size()> reads{};
  std::ranges::transform(kReportedBlocks, reads.begin(), [&file](std::uint64_t block) { return ReadBlock(file, block); });
  if (!std::ranges::all_of(reads, [](const BlockRead &read) { return read.read; })) {
    answer.Refuse(http::kStatusUnavailable, kReasonUnreadable);
    return;
  }
  json::Writer &body = answer.Body();
  body.BeginObject();
  body.Key(kKeyBlocks);
  body.BeginArray();
  for (std::size_t index = 0; index < reads.size(); ++index) {
    body.BeginObject();
    body.Key(kKeyBlock);
    body.Integer(static_cast<std::int64_t>(kReportedBlocks.at(index)));
    body.Key(kKeyFirst);
    body.Integer(reads.at(index).first);
    body.Key(kKeyUniform);
    body.Bool(reads.at(index).uniform);
    body.EndObject();
  }
  body.EndArray();
  body.EndObject();
}

}  // namespace

admin::RouteAccess P157Routes::AccessOf(http::Method method, std::string_view path) const {
  const bool post = method == http::Method::kPost && (path == kPathCreate || path == kPathRemove);
  const bool get = method == http::Method::kGet && path == kPathBlocks;
  return post || get ? admin::RouteAccess::kSession : admin::RouteAccess::kNone;
}

void P157Routes::Handle(const admin::Request &request, admin::Answer &answer) {
  const std::string_view path = request.head->path;
  if (path == kPathCreate) {
    if (CreateImage()) {
      answer.Succeed();
    } else {
      answer.Refuse(http::kStatusUnavailable, kReasonNotMade);
    }
  } else if (path == kPathRemove) {
    if (RemoveImage()) {
      answer.Succeed();
    } else {
      answer.Refuse(http::kStatusUnavailable, kReasonNotRemoved);
    }
  } else {
    ShowBlocks(answer);
  }
}

}  // namespace prvsly
