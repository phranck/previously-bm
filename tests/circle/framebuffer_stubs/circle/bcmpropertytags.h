/**
 * @file bcmpropertytags.h
 * @brief Display-dimension property tags for framebuffer host tests.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_STUBS_BCMPROPERTYTAGS_H_
#define PRVSLY_TESTS_CIRCLE_STUBS_BCMPROPERTYTAGS_H_

#include <circle/types.h>

/// The display-dimensions request, matching Circle's property interface.
constexpr u32 PROPTAG_GET_DISPLAY_DIMENSIONS = 0x00040003;

/** @brief A property tag header. */
struct TPropertyTag {
  u32 nTagId = 0;        ///< The requested tag.
  u32 nValueBufSize = 0; ///< The value buffer's bytes.
  u32 nValueLength = 0;  ///< The returned value's bytes.
};

/** @brief Display dimensions returned by the test property tags. */
struct TPropertyTagDisplayDimensions {
  TPropertyTag Tag{};  ///< The tag header, unused by the double.
  u32 nWidth = 0;      ///< Pixels per row.
  u32 nHeight = 0;     ///< Rows.
};

namespace framebuffer_test {

/** @brief The display-dimension answer used by the next property request. */
struct DisplayTag {
  u32 width = 640;       ///< Pixels per row.
  u32 height = 480;      ///< Rows.
  bool present = true;   ///< Whether the request succeeds.
};

/// The answer used by the next request; host tests set it per case.
inline DisplayTag g_DisplayTag{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): state of the host double

}  // namespace framebuffer_test

/** @brief Returns the configured display dimensions without firmware. */
class CBcmPropertyTags {
public:
  /**
   * @brief Answers a display-dimensions request.
   * @param tag_id The requested tag.
   * @param tag Where the dimensions go.
   * @param tag_size The size of @p tag.
   * @param request_parameter_size Unused request parameter bytes.
   * @return `TRUE` for a present display-dimensions answer of the right size.
   */
  boolean GetTag(u32 tag_id, void *tag, unsigned tag_size, unsigned request_parameter_size = 0) {
    static_cast<void>(request_parameter_size);
    if (tag_id != PROPTAG_GET_DISPLAY_DIMENSIONS || tag_size != sizeof(TPropertyTagDisplayDimensions) || !framebuffer_test::g_DisplayTag.present) {
      return FALSE;
    }
    auto *dimensions = static_cast<TPropertyTagDisplayDimensions *>(tag);
    dimensions->nWidth = framebuffer_test::g_DisplayTag.width;
    dimensions->nHeight = framebuffer_test::g_DisplayTag.height;
    return TRUE;
  }
};

#endif  // PRVSLY_TESTS_CIRCLE_STUBS_BCMPROPERTYTAGS_H_
