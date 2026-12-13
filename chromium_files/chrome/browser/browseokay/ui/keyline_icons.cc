// Copyright 2026 Okayok AI
// Icons adapted from Keyline Icons (https://keylineicons.com), MIT License.
// Standard specification: 24x24 viewBox, Stroke style, Rounded caps/joins, Weight 2.

#include "chrome/browser/browseokay/ui/keyline_icons.h"

#include <initializer_list>
#include <vector>

#include "base/no_destructor.h"
#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_flags.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/utils/SkParsePath.h"
#include "ui/gfx/canvas.h"

namespace browseokay {
namespace {

std::vector<SkPath> ParseSvgPaths(std::initializer_list<const char*> d_list) {
  std::vector<SkPath> out;
  out.reserve(d_list.size());
  for (const char* d : d_list) {
    if (auto parsed = SkParsePath::FromSVGString(d)) {
      out.push_back(*parsed);
    }
  }
  return out;
}

const std::vector<SkPath>& GetPaths(KeylineIcon icon) {
  switch (icon) {
    case KeylineIcon::kAgent: {
      static const base::NoDestructor<std::vector<SkPath>> paths(ParseSvgPaths({
          "M4.5686 16.353 C2.915 14.8839 2 12.9769 2 11 C2 6.5817 6.4772 3 "
          "12 3 C17.5228 3 22 6.5817 22 11 C22 15.4183 17.5228 19 12 19 "
          "C11.1845 19 10.3721 18.9202 9.5808 18.7624 L5 21 L4.5686 16.353 Z",
          "M11 8.6028L11.4521 11.5685M14.9543 8L15.4064 10.9657",
      }));
      return *paths;
    }
    case KeylineIcon::kSpaces: {
      static const base::NoDestructor<std::vector<SkPath>> paths(ParseSvgPaths({
          "M3 16C3 14.8954 3.8954 14 5 14L8 14C9.1046 14 10 14.8954 10 16"
          "L10 19C10 20.1046 9.1046 21 8 21L5 21C3.8954 21 3 20.1046 3 19"
          "L3 16ZM3 5C3 3.8954 3.8954 3 5 3L8 3C9.1046 3 10 3.8954 10 5"
          "L10 8C10 9.1046 9.1046 10 8 10L5 10C3.8954 10 3 9.1046 3 8L3 5Z"
          "M14 16C14 14.8954 14.8954 14 16 14L19 14C20.1046 14 21 14.8954 21 "
          "16L21 19C21 20.1046 20.1046 21 19 21L16 21C14.8954 21 14 20.1046 "
          "14 19L14 16ZM14 5C14 3.8954 14.8954 3 16 3L19 3C20.1046 3 21 "
          "3.8954 21 5L21 8C21 9.1046 20.1046 10 19 10L16 10C14.8954 10 14 "
          "9.1046 14 8L14 5Z",
      }));
      return *paths;
    }
    case KeylineIcon::kBroom: {
      static const base::NoDestructor<std::vector<SkPath>> paths(ParseSvgPaths({
          "M11.6106 13.5362C10.257 14.466 6.6399 16.1295 3 15.3456C5.8769 "
          "18.8355 12.2148 24.7603 14.5521 20.5399C15.1662 19.4704 16.3379 "
          "17.1141 16.1118 16.2453ZM11.6106 13.5362C12.0558 12.2895 13.5424 "
          "10.069 15.9271 11.1603M16.1118 16.2453C16.9171 15.0561 18.0077 "
          "12.3742 15.9271 11.1603M15.9271 11.1603L21 2",
      }));
      return *paths;
    }
  }
}

}  // namespace

void DrawKeylineIcon(gfx::Canvas* canvas,
                     const gfx::PointF& center,
                     KeylineIcon icon,
                     float size_dp,
                     SkColor color,
                     float stroke_width_24) {
  if (!canvas || size_dp <= 0.f) {
    return;
  }
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setStyle(cc::PaintFlags::kStroke_Style);
  flags.setStrokeWidth(stroke_width_24);
  flags.setStrokeCap(cc::PaintFlags::kRound_Cap);
  flags.setStrokeJoin(cc::PaintFlags::kRound_Join);
  flags.setColor(color);

  const float scale = size_dp / 24.f;
  cc::PaintCanvas* sk = canvas->sk_canvas();
  sk->save();
  sk->translate(center.x() - size_dp * 0.5f, center.y() - size_dp * 0.5f);
  sk->scale(scale, scale);
  for (const SkPath& path : GetPaths(icon)) {
    canvas->DrawPath(path, flags);
  }
  sk->restore();
}

}  // namespace browseokay
