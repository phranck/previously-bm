/**
 * @file scroller.cpp
 * @brief A scroller of the kit: see `scroller.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/scroller.hpp"

#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/trough.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cmath>

namespace prvsly::nextstep {

namespace {

/// The arrow buttons at the bar's foot, up then down.
constexpr int kArrows = 2;

/**
 * @brief Draws one arrow button, its arrow centered in it.
 * @param canvas Where.
 * @param button The button.
 * @param arrow Its arrow.
 */
void DrawArrowButton(Canvas &canvas, const Rect &button, const kit::Picture &arrow) {
  canvas.Fill(button, Color565(kit::kLight));
  DrawEdge(canvas, button, Edge::Raised);
  // Centered to a fraction and put on the nearest pixel, as a browser
  // centers the kit's arrow in its button.
  const auto centered = [](int start, int room, int size) {
    return static_cast<int>(std::lround(static_cast<float>(start) + (static_cast<float>(room - size) / static_cast<float>(kSides))));
  };
  DrawPicture(canvas,
              {.column = centered(button.left, button.width, arrow.width), .row = centered(button.top, button.height, arrow.height)},
              arrow);
}

/** @brief Where a bar's face holds its trough and its two arrow buttons. */
struct BarParts {
  Rect trough{};  ///< The checkered trough, before the arrows; nothing by default.
  Rect back{};    ///< The first arrow button, up or left; nothing by default and for a bar without arrows.
  Rect forward{}; ///< The second, down or right; nothing by default and for a bar without arrows.
};

/**
 * @brief Where a bar's face holds its parts.
 * @param face The face.
 * @param bar What it shows.
 * @return Its trough, and its arrows' buttons where the content runs past the view.
 */
BarParts PartsOf(const Rect &face, const BarFace &bar) {
  const bool down = bar.way == BarWay::Down;
  const bool scrolls = bar.content > bar.showing;
  // The arrows at the far end, a light line before each.
  const int arrows = scrolls ? kArrows * (kit::kScrollerFace + kit::kScrollerLine) : 0;
  BarParts parts{.trough = down ? Rect{.left = face.left, .top = face.top, .width = face.width, .height = face.height - arrows}
                                : Rect{.left = face.left, .top = face.top, .width = face.width - arrows, .height = face.height}};
  if (!scrolls) {
    return parts;
  }
  const int first = (down ? parts.trough.top + parts.trough.height : parts.trough.left + parts.trough.width) + kit::kScrollerLine;
  const int second = first + kit::kScrollerFace + kit::kScrollerLine;
  if (down) {
    parts.back = {.left = face.left, .top = first, .width = face.width, .height = kit::kScrollerFace};
    parts.forward = {.left = face.left, .top = second, .width = face.width, .height = kit::kScrollerFace};
  } else {
    parts.back = {.left = first, .top = face.top, .width = kit::kScrollerFace, .height = face.height};
    parts.forward = {.left = second, .top = face.top, .width = kit::kScrollerFace, .height = face.height};
  }
  return parts;
}

/**
 * @brief The bar of a scroller, down the left of its view.
 * @param box The scroller.
 * @return The bar: the view's height, `kit::kScroller` less the frame line across.
 */
Rect BarOf(const Rect &box) {
  const Rect content = ScrollerContent(box);
  return {.left = content.left - kit::kScroller, .top = content.top, .width = kit::kScroller - kit::kFrameLine, .height = content.height};
}

/**
 * @brief The face of a scroller's bar, inside the bar's light line.
 * @param box The scroller.
 * @return The face.
 */
Rect FaceOf(const Rect &box) {
  const Rect bar = BarOf(box);
  return {.left = bar.left + kit::kScrollerLine,
          .top = bar.top + kit::kScrollerLine,
          .width = bar.width - (kSides * kit::kScrollerLine),
          .height = bar.height - (kSides * kit::kScrollerLine)};
}

/**
 * @brief What a scroller's bar shows.
 * @param box The scroller.
 * @param view What the view holds and how far it is scrolled.
 * @return The bar's face's content.
 */
BarFace BarFaceOf(const Rect &box, const ScrollerView &view) {
  return {.way = BarWay::Down, .content = view.content, .showing = ScrollerContent(box).height, .scrolled = view.scrolled};
}

}  // namespace

void DrawBarFace(Canvas &canvas, const Rect &face, const BarFace &bar) {
  const bool down = bar.way == BarWay::Down;
  const BarParts parts = PartsOf(face, bar);
  const Rect &trough = parts.trough;
  FillTrough(canvas, trough, {.column = trough.left, .row = trough.top});
  if (bar.content <= bar.showing) {
    return;
  }
  DrawArrowButton(canvas, parts.back, down ? kit::kArrowUp : kit::kArrowLeft);
  DrawArrowButton(canvas, parts.forward, down ? kit::kArrowDown : kit::kArrowRight);
  const auto room = static_cast<float>(down ? trough.height : trough.width);
  const float size =
      std::max(static_cast<float>(kit::kSmallestKnob), room * static_cast<float>(bar.showing) / static_cast<float>(bar.content));
  const int overflow = bar.content - bar.showing;
  const float along = (room - size) * static_cast<float>(std::clamp(bar.scrolled, 0, overflow)) / static_cast<float>(overflow);
  DrawKnob(canvas,
           down ? KnobLayout{.left = static_cast<float>(trough.left),
                             .top = static_cast<float>(trough.top) + along,
                             .width = static_cast<float>(trough.width),
                             .height = size}
                : KnobLayout{.left = static_cast<float>(trough.left) + along,
                             .top = static_cast<float>(trough.top),
                             .width = size,
                             .height = static_cast<float>(trough.height)},
           true);
}

Rect ScrollerContent(const Rect &box) {
  // Inside the edge's outer line all round, and its inner line along the
  // top and the left, and right of the bar (`kit/scroller.css`).
  const int inset = kSides * kit::kEdgeBorder;
  return {.left = box.left + inset + kit::kScroller,
          .top = box.top + inset,
          .width = box.width - inset - kit::kEdgeBorder - kit::kScroller,
          .height = box.height - inset - kit::kEdgeBorder};
}

BarArrow BarArrowAt(const Rect &face, const BarFace &bar, Point pixel) {
  if (bar.content <= bar.showing) {
    return BarArrow::None;
  }
  const BarParts parts = PartsOf(face, bar);
  const auto inside = [pixel](const Rect &rect) {
    return pixel.column >= rect.left && pixel.column < rect.left + rect.width && pixel.row >= rect.top &&
           pixel.row < rect.top + rect.height;
  };
  if (inside(parts.back)) {
    return BarArrow::Back;
  }
  return inside(parts.forward) ? BarArrow::Forward : BarArrow::None;
}

BarArrow ScrollerArrowAt(const Rect &box, const ScrollerView &view, Point pixel) {
  return BarArrowAt(FaceOf(box), BarFaceOf(box, view), pixel);
}

void DrawScroller(Canvas &canvas, const Rect &box, const ScrollerView &view) {
  DrawEdge(canvas, box, Edge::Sunken);
  const Rect bar = BarOf(box);
  canvas.Fill(bar, Color565(kit::kLight));
  canvas.Fill({.left = bar.left + bar.width, .top = bar.top, .width = kit::kFrameLine, .height = bar.height}, Color565(kit::kBlack));
  DrawBarFace(canvas, FaceOf(box), BarFaceOf(box, view));
}

}  // namespace prvsly::nextstep
