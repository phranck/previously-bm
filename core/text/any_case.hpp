/**
 * @file any_case.hpp
 * @brief Texts compared in any case, an ASCII letter's capital the same as
 *        its small letter.
 *
 * The card's file names are compared so: a ROM's name and its revision
 * (`emulator/previous/machine/machine_rules.cpp`), and a disk image's
 * extension (`core/next/next_images.cpp`), as the FAT card keeps them in
 * whichever case they were written. Bytes past ASCII compare as they are.
 * Pure, so `any_case_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_ANY_CASE_HPP_
#define PRVSLY_CORE_TEXT_ANY_CASE_HPP_

#include <string_view>

namespace prvsly {

/**
 * @brief Whether two texts are the same, in any case.
 * @param text The text.
 * @param other The other.
 * @return `true` if they are, `false` if not, and for two of different
 *         lengths.
 */
[[nodiscard]] bool EqualAnyCase(std::string_view text, std::string_view other);

/**
 * @brief Whether a text holds another, in any case.
 * @param text The text.
 * @param part The other; an empty one is in every text.
 * @return `true` if it does, `false` if not.
 */
[[nodiscard]] bool ContainsAnyCase(std::string_view text, std::string_view part);

/**
 * @brief Whether a text ends with another, in any case.
 * @param text The text.
 * @param end The other.
 * @return `true` if it does, `false` if not, and for a text shorter than
 *         @p end.
 */
[[nodiscard]] bool EndsAnyCase(std::string_view text, std::string_view end);

/**
 * @brief Whether a text comes before another in the alphabet, in any case,
 *        byte by byte.
 * @param text The text.
 * @param other The other.
 * @return `true` if it does, and for a text that begins the other; `false`
 *         if not, and for two the same in any case.
 */
[[nodiscard]] bool BeforeAnyCase(std::string_view text, std::string_view other);

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_ANY_CASE_HPP_
