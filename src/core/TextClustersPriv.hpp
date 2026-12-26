#ifndef SRC_CORE_TEXT_CLUSTERS_PRIV_HPP
#define SRC_CORE_TEXT_CLUSTERS_PRIV_HPP

#include <hb.h>

namespace glacier::detail {
inline bool regional(hb_codepoint_t code) {
  return code >= 0x1f1e6 && code <= 0x1f1ff;
}

// Shaped clusters can contain several letters in one ligature. Keep the
// editable boundaries separate from the glyph positions used for painting.
inline bool joins(hb_codepoint_t previous, hb_codepoint_t code, int regionalCount) {
  if (previous == '\r' && code == '\n') {
    return true;
  }

  if (previous == '\n' || previous == '\r' || code == '\n' || code == '\r') {
    return false;
  }

  auto* unicode = hb_unicode_funcs_get_default();
  const auto category = hb_unicode_general_category(unicode, code);
  if (category == HB_UNICODE_GENERAL_CATEGORY_NON_SPACING_MARK || category == HB_UNICODE_GENERAL_CATEGORY_SPACING_MARK || category == HB_UNICODE_GENERAL_CATEGORY_ENCLOSING_MARK) {
    return true;
  }

  if (code == 0x200d || code == 0x200c || (code >= 0x1f3fb && code <= 0x1f3ff) || (code >= 0xe0020 && code <= 0xe007f)) {
    return true;
  }

  if ((previous == 0x200d && code >= 0x2300) || hb_unicode_combining_class(unicode, previous) == HB_UNICODE_COMBINING_CLASS_VIRAMA) {
    return true;
  }

  if (regional(code)) {
    return regionalCount % 2 != 0;
  }

  // Decomposed Hangul syllables.
  if (code >= 0x1160 && code <= 0x11a7) {
    return previous >= 0x1100 && previous <= 0x11a7;
  }

  return code >= 0x11a8 && code <= 0x11ff && ((previous >= 0x1160 && previous <= 0x11ff) || (previous >= 0xac00 && previous <= 0xd7a3));
}
} // namespace glacier::detail

#endif
