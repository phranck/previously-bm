/**
 * @file nd_sdl.cpp
 * @brief The NeXTdimension's display holder without an SDL window.
 *
 * Previously presents the selected monitor through its own framebuffer. The
 * board still constructs this holder, but no second host window or repaint
 * thread exists.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

/** @cond */
#include "third_party/previous/src/dimension/nd_sdl.hpp"

#ifdef ENABLE_RENDERING_THREAD
NDSDL::NDSDL(int slot_number, uint32_t *vram_pointer)
    : slot(slot_number), vram(vram_pointer), ndWindow(nullptr), ndRenderer(nullptr), ndTexture(nullptr), doRepaint(false), blitNDFB{}, repaintThread(nullptr) {}
#else
NDSDL::NDSDL(int slot_number, uint32_t *vram_pointer) : slot(slot_number), vram(vram_pointer), ndWindow(nullptr), ndRenderer(nullptr), ndTexture(nullptr) {}
#endif

void NDSDL::repaint() {}

void NDSDL::init() {}

void NDSDL::uninit() {}

void NDSDL::destroy() {
  ndTexture = nullptr;
  ndRenderer = nullptr;
  ndWindow = nullptr;
}

void NDSDL::resize(float scale) { static_cast<void>(scale); }

void NDSDL::titlebar(bool show) { static_cast<void>(show); }
/** @endcond */

#ifndef ENABLE_RENDERING_THREAD
/** @brief Accepts a repaint request without creating an SDL repaint thread. */
void nd_sdl_repaint() {}
#endif

/** @brief Accepts a titlebar change without a host window. @param show Whether a titlebar was requested. */
void nd_sdl_titlebar(bool show) { static_cast<void>(show); }

/** @brief Accepts a resize without a host window. @param scale The requested scale. */
void nd_sdl_resize(float scale) { static_cast<void>(scale); }

/** @brief Accepts a show request without a host window. */
void nd_sdl_show() {}

/** @brief Accepts a hide request without a host window. */
void nd_sdl_hide() {}
