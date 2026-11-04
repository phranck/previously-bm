/**
 * @file copy_text.hpp
 * @brief Text into a C string's buffer, cut to fit.
 *
 * For C interfaces that hand a buffer to write a name or a line into: the
 * Pi's and the desktop simulator's `host/` calls
 * (`boards/raspberry-pi/kernel/host_entry.cpp`,
 * `boards/desktop/simulator/host_entry.cpp`), and the emulator's paths,
 * names and messages (`emulator/previous/`). Pure, so `text_line_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_COPY_TEXT_HPP_
#define PRVSLY_CORE_TEXT_COPY_TEXT_HPP_

#include <span>
#include <string_view>

namespace prvsly {

/**
 * @brief Writes text and a NUL into a buffer, as much of the text as fits.
 * @param text Any text; past `out.size() - 1` characters it is cut.
 * @param out The buffer, any size; nothing is written to an empty one.
 */
void CopyText(std::string_view text, std::span<char> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_COPY_TEXT_HPP_
