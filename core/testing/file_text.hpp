/**
 * @file file_text.hpp
 * @brief A file's whole text, for the host tests that read a file of the tree, such as a recorded answer in a module's `testdata/`.
 *
 * The host tests run from the tree's root, so a path from there reaches the
 * file.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TESTING_FILE_TEXT_HPP_
#define PRVSLY_CORE_TESTING_FILE_TEXT_HPP_

#include <fstream>
#include <iterator>
#include <string>

namespace prvsly::test {

/**
 * @brief A file's whole text.
 * @param path Its path from the tree's root.
 * @return Its bytes; empty if it cannot be read.
 */
[[nodiscard]] inline std::string FileText(const char *path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

}  // namespace prvsly::test

#endif  // PRVSLY_CORE_TESTING_FILE_TEXT_HPP_
