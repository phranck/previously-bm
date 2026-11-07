/**
 * @file secure_text.hpp
 * @brief Text whose bytes must not be left behind after its use.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_SECURE_TEXT_HPP_
#define PRVSLY_CORE_TEXT_SECURE_TEXT_HPP_

#include <cstddef>
#include <span>

namespace prvsly {

/**
 * @brief Overwrites text through a volatile pointer, so the compiler keeps the writes.
 * @param text The bytes to overwrite with zeroes.
 */
inline void ClearTextSecurely(std::span<char> text) {
  volatile char *const out = text.data();
  for (std::size_t index = 0; index < text.size(); ++index) {
    out[index] = 0;
  }
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_SECURE_TEXT_HPP_
