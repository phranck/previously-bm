/**
 * @file card_system.cpp
 * @brief `card-system`, the program that puts a system onto a release's card
 *        image (`scripts/build/card_image.py`).
 *
 *     card-system ARCHIVE SYSTEM CARD
 *
 * Unpacks the mirror's archive ARCHIVE of the system SYSTEM of the table
 * (`kKnownSystems`) into the folder CARD that becomes the card's root, as
 * `UnpackSystem()` says, and writes `previous.cfg` there for `kCardMachine`
 * starting the system's disk (`WriteCardConfig()`). Ends with `0` once done,
 * and with `1` and a line on the standard error otherwise.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/card-system/card_files.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::card_system::UnpackEnd;

/// The words the program takes after its name: the archive, the system and the card's folder.
constexpr std::size_t kWords = 3;
/// How the program is called, for the line a wrong call gets.
constexpr std::string_view kUsage = "usage: card-system ARCHIVE SYSTEM CARD";

/**
 * @brief Says why the program ends, on the standard error.
 * @param line What went wrong.
 * @return `EXIT_FAILURE`, which the program ends with.
 */
int Fail(std::string_view line) {
  std::cerr << "card-system: " << line << '\n';
  return EXIT_FAILURE;
}

/**
 * @brief Reads a file whole.
 * @param path Its path.
 * @return Its bytes; none if it cannot be read.
 */
std::optional<std::vector<std::uint8_t>> ReadFile(const std::filesystem::path &path) {
  std::ifstream file{path, std::ios::binary};
  if (!file) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
  if (file.bad()) {
    return std::nullopt;
  }
  return bytes;
}

/**
 * @brief Puts a system onto a card's folder: its disk and ROMs, and `previous.cfg`.
 * @param archive_path The archive's path.
 * @param identifier The system's identifier.
 * @param card The card's folder.
 * @return The program's exit status.
 */
int PutSystem(const std::string &archive_path, std::string_view identifier, const std::string &card) {
  const prvsly::admin::KnownSystem *system = prvsly::admin::FindSystem(identifier);
  if (system == nullptr) {
    return Fail("no system is called " + std::string{identifier});
  }
  std::optional<std::vector<std::uint8_t>> archive = ReadFile(archive_path);
  if (!archive) {
    return Fail("cannot read " + archive_path);
  }
  const UnpackEnd end = prvsly::card_system::UnpackSystem(std::move(*archive), *system, card);
  if (end != UnpackEnd::kDone) {
    return Fail(std::string{system->identifier} + ": " + std::string{prvsly::card_system::UnpackEndText(end)});
  }
  if (!prvsly::card_system::WriteCardConfig(*system, card)) {
    return Fail(std::string{system->identifier} + ": cannot write the emulator's configuration");
  }
  return EXIT_SUCCESS;
}

}  // namespace

/**
 * @brief Puts the system the words name onto the card's folder.
 * @param argc How many words the program was called with.
 * @param argv The words, the program's name first.
 * @return `EXIT_SUCCESS` once done; `EXIT_FAILURE` otherwise, also where memory ran out.
 */
int main(int argc, char *argv[]) {
  try {
    const std::span<char *> arguments{argv, static_cast<std::size_t>(argc)};
    const std::vector<std::string> words(arguments.begin() + (arguments.empty() ? 0 : 1), arguments.end());
    if (words.size() != kWords) {
      return Fail(kUsage);
    }
    return PutSystem(words.at(0), words.at(1), words.at(2));
  } catch (const std::exception &error) {
    return Fail(error.what());
  }
}
