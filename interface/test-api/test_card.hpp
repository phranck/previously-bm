/**
 * @file test_card.hpp
 * @brief A test card the size of the Control Board's picture, which a test build
 *        shows in place of the NeXT's (`TestApiCard()` in
 *        `testapi.hpp`).
 *
 * Its pixels tell at a glance how a display shows it. A checker of single
 * pixels in NeXTSTEP's two grays stays a sharp checker only at a whole
 * multiple of the card's own pixels, and blurs to an even gray at any other
 * size. A white and a black ring round its edge show whether all of it is
 * there, and a black cross marks its middle.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_TEST_API_TEST_CARD_HPP_
#define PRVSLY_INTERFACE_TEST_API_TEST_CARD_HPP_

#include <cstdint>
#include <span>

namespace prvsly {

/// The test card's width: `800` pixels, the Control Board's picture's.
constexpr int kTestCardWidth = 800;
/// The test card's height: `600` rows, the Control Board's picture's.
constexpr int kTestCardHeight = 600;

/**
 * @brief Draws the test card.
 * @param pixels Its pixels, RGB565 as `core/picture/rgb565.h` lays it out,
 *        `kTestCardWidth` times `kTestCardHeight` of them row after row; with
 *        fewer nothing is drawn, and past them nothing is touched.
 */
void DrawTestCard(std::span<std::uint16_t> pixels);

}  // namespace prvsly

#endif  // PRVSLY_INTERFACE_TEST_API_TEST_CARD_HPP_
