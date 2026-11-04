/**
 * @file next_images.cpp
 * @brief The disk images a NeXT's drives take: see `next_images.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_images.hpp"

#include "core/text/any_case.hpp"

#include <algorithm>

namespace prvsly::next {

namespace {

/// What stands before a file name's extension: `'.'`.
constexpr char kExtensionDot = '.';

}  // namespace

std::optional<ImageKind> ImageKindOfExtension(std::string_view extension) {
  const auto found =
      std::ranges::find_if(kImageTypes, [extension](const ImageType &type) { return EqualAnyCase(type.extension, extension); });
  if (found == kImageTypes.end()) {
    return std::nullopt;
  }
  return found->kind;
}

std::optional<ImageKind> ImageKindOf(std::string_view file_name) {
  const std::size_t dot = file_name.rfind(kExtensionDot);
  if (dot == std::string_view::npos) {
    return std::nullopt;
  }
  return ImageKindOfExtension(file_name.substr(dot + 1));
}

ScsiDevice ScsiDeviceFor(ImageKind kind) {
  switch (kind) {
    case ImageKind::CdRom:
      return ScsiDevice::CdRom;
    case ImageKind::FloppyDisk:
      return ScsiDevice::Floppy;
    case ImageKind::HardDisk:
    case ImageKind::OpticalDisk:
      break;
  }
  return ScsiDevice::HardDisk;
}

bool ImagePath::Set(std::string_view path) {
  if (path.size() >= m_Text.size()) {
    return false;
  }
  std::ranges::copy(path, m_Text.begin());
  m_nLength = path.size();
  return true;
}

std::string_view ImagePath::FileName() const {
  const std::string_view whole = View();
  const std::size_t slash = whole.rfind(kPathSeparator);
  return slash == std::string_view::npos ? whole : whole.substr(slash + 1);
}

}  // namespace prvsly::next
