// Copyright 2026 Okayok AI
// Icons adapted from Keyline Icons (https://keylineicons.com), MIT License.
// Standard specification: 24x24 viewBox, Stroke style, Rounded caps/joins, Weight 2.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_KEYLINE_ICONS_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_KEYLINE_ICONS_H_

#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/point_f.h"

namespace gfx {
class Canvas;
}  // namespace gfx

namespace browseokay {

enum class KeylineIcon {
  kAgent,
  kSpaces,
  kBroom,
};

// Draws a Keyline 24x24 stroke icon centered at `center` scaled to `size_dp`.
void DrawKeylineIcon(gfx::Canvas* canvas,
                     const gfx::PointF& center,
                     KeylineIcon icon,
                     float size_dp,
                     SkColor color,
                     float stroke_width_24 = 2.0f);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_KEYLINE_ICONS_H_
