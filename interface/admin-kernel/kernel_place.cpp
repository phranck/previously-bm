/**
 * @file kernel_place.cpp
 * @brief How a new kernel takes the running one's place: see `kernel_place.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-kernel/kernel_place.hpp"

#include "interface/admin-kernel/config_lines.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kOsPrefixKey = "os_prefix=";  ///< What a `config.txt` line that names the prefix starts with.
constexpr char kComment = '#';                           ///< What a `config.txt` comment starts with, which turns a prefix line off.

}  // namespace

std::optional<std::string_view> OsPrefixOf(std::string_view config) {
  std::optional<std::string_view> named;
  EachConfigLine(config, [&named](ConfigLine line) {
    if (line.text.starts_with(kOsPrefixKey)) {
      named = line.text.substr(kOsPrefixKey.size());
    }
    return false;
  });
  return named;
}

std::string_view BootFolder(std::string_view config) {
  constexpr std::string_view start = "start_file=";
  constexpr std::string_view pair = "start4.elf\nfixup_file=";
  constexpr std::size_t length = 9;  // pv, six decimal digits and a slash
  const auto prefix = OsPrefixOf(config).value_or("");
  if (prefix.size() != length + 2 || !prefix.starts_with("pv") || (!prefix.ends_with("/a/") && !prefix.ends_with("/b/")) ||
      prefix.substr(2, length - 3).find_first_not_of("0123456789") != std::string_view::npos) {
    return {};
  }
  const auto folder = prefix.substr(0, length);
  for (const auto part : {start, folder, pair, folder, std::string_view{"fixup4.dat\n"}}) {
    if (!config.starts_with(part)) {
      return {};
    }
    config.remove_prefix(part.size());
  }
  return folder;
}

std::optional<ConfigEdit> PrefixLineEdit(std::string_view config, bool named) {
  if (const auto folder = BootFolder(config); !folder.empty()) {
    const auto prefix = OsPrefixOf(config).value_or("");
    if (prefix.ends_with("b/") == named) {
      return std::nullopt;
    }
    return ConfigEdit{.offset = static_cast<std::size_t>(prefix.data() - config.data()) + folder.size(), .bytes = named ? "b" : "a"};
  }
  const std::string_view from = named ? kPrefixLineOff : kPrefixLineOn;
  const std::string_view to = named ? kPrefixLineOn : kPrefixLineOff;
  std::optional<ConfigEdit> edit;
  EachConfigLine(config, [&](ConfigLine line) {
    if (line.text == from) {
      edit = ConfigEdit{.offset = line.start, .bytes = to};
    }
    return edit.has_value();
  });
  return edit;
}

bool CardConfigReady(std::string_view config) {
  std::size_t prefix_lines = 0;
  bool ours = false;
  const bool generation = !BootFolder(config).empty();
  EachConfigLine(config, [&](ConfigLine line) {
    const std::string_view setting = line.text.starts_with(kComment) ? line.text.substr(1) : line.text;
    if (setting.starts_with(kOsPrefixKey)) {
      ++prefix_lines;
      ours = generation || ((line.text == kPrefixLineOn || line.text == kPrefixLineOff) && EditInOneSector({.offset = line.start, .bytes = line.text}));
    }
    return false;
  });
  return prefix_lines == 1 && ours;
}

bool EditInOneSector(const ConfigEdit &edit) {
  if (edit.bytes.empty()) {
    return true;
  }
  return edit.offset / kCardSectorBytes == (edit.offset + edit.bytes.size() - 1) / kCardSectorBytes;
}

KernelSlot BootedSlot(KernelFiles &files, const KernelPaths &paths) {
  static_cast<void>(paths);  // The prefix line alone decides: the firmware does not fall back from a named prefix.
  return files.Prefix() == PrefixState::kKernelFolder ? KernelSlot::kPreferred : KernelSlot::kRoot;
}

KernelSlot TargetSlot(KernelFiles &files, const KernelPaths &paths) {
  return BootedSlot(files, paths) == KernelSlot::kPreferred ? KernelSlot::kRoot : KernelSlot::kPreferred;
}

bool KernelStartable(KernelFiles &files, const KernelPaths &paths, const std::optional<crypto::Sha256Digest> &expected) {
  const PrefixState prefix = files.Prefix();
  if (prefix != PrefixState::kNone && prefix != PrefixState::kKernelFolder) {
    return false;  // The firmware would start a kernel no install put there, or what it starts is not known.
  }
  const std::string_view started = prefix == PrefixState::kKernelFolder ? paths.preferred : paths.root;
  const std::optional<crypto::Sha256Digest> digest = files.Digest(started);
  return digest.has_value() && (!expected || *digest == *expected);
}

KernelPlacement PutKernelInPlace(KernelFiles &files, const KernelPaths &paths, KernelSlot target, const crypto::Sha256Digest &expected) {
  const bool into_preferred = target == KernelSlot::kPreferred;
  const std::string_view incoming = into_preferred ? paths.preferred_incoming : paths.root_incoming;
  const std::string_view slot = into_preferred ? paths.preferred : paths.root;
  const std::string_view old_kernel = into_preferred ? paths.root : paths.preferred;
  if (files.Digest(incoming) != expected || !files.ConfigReady() || (into_preferred && !files.DeviceTreesReady())) {
    static_cast<void>(files.Remove(incoming));  // A kernel that is not what was sent, or a card without the layout, never starts it.
    return {};
  }
  // The target slot does not start: what it holds is a kernel left from before, never the running one.
  if (!files.Remove(slot) || !files.Rename(incoming, slot)) {
    return {};
  }
  // The prefix line is the switch, turned only once the place it points at holds the new kernel; the old kernel goes after it.
  if (!(into_preferred ? files.NamePrefix() : files.UnnamePrefix())) {
    return {};
  }
  static_cast<void>(files.Remove(old_kernel));
  return {.made = into_preferred ? KernelSwitch::kNamedPrefix : KernelSwitch::kUnnamedPrefix};
}

}  // namespace prvsly::admin
