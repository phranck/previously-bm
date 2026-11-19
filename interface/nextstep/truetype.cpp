/**
 * @file truetype.cpp
 * @brief stb_truetype's code, compiled once, for the menu's text
 *        (`text.cpp`).
 *
 * The build takes `third_party/stb/` as a system's headers (`-isystem`),
 * so stb_truetype's code is held to its own standard rather than the
 * bar's, as Previous's and Circle's are, and clang-tidy reports nothing
 * inside it. It is kept unchanged (`docs/acknowledgments.md`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#define STB_TRUETYPE_IMPLEMENTATION  // NOLINT(cppcoreguidelines-macro-usage): stb_truetype's switch for its code
#include <stb_truetype.h>
