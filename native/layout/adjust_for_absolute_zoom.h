// What CSSOM View gives a script from the geometry of a box, which is in
// layout's units, so with the zoom in them: divided by that zoom, as Blink's
// AdjustForAbsoluteZoom divides it. Chrome 157 standardizes the browser's
// zoom, so client rects and quads divide by the frame's zoom, which here is
// the scale of the Machine's display (StyleEngine::InitialZoom()), and the
// sizes and offsets by the effective zoom of the box's style, which holds CSS
// `zoom` too.
//
// Upstream: third_party/blink/renderer/core/layout/adjust_for_absolute_zoom.h
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.h

#ifndef MITTO_LAYOUT_ADJUST_FOR_ABSOLUTE_ZOOM_H_
#define MITTO_LAYOUT_ADJUST_FOR_ABSOLUTE_ZOOM_H_

#include <limits>

#include "mitto/dom/document.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class AdjustForAbsoluteZoom {
 public:
  AdjustForAbsoluteZoom() = delete;

  // The frame's zoom, as Blink's LocalFrame::LayoutZoomFactor() has it, as
  // the browser's zoom is standardized.
  static float GetAbsoluteZoom(const LayoutObject& layout_object) {
    if (const StyleEngine* engine =
            layout_object.GetDocument().GetStyleEngine()) {
      return engine->InitialZoom();
    }
    return layout_object.Style().EffectiveZoom();
  }

  static int AdjustInt(int value, float zoom_factor) {
    if (zoom_factor == 1) {
      return value;
    }
    // Needed because computeLengthInt truncates (rather than rounds) when
    // scaling up.
    float fvalue = value;
    if (zoom_factor > 1) {
      if (value < 0) {
        fvalue -= 0.5f;
      } else {
        fvalue += 0.5f;
      }
    }

    return RoundForImpreciseConversion(fvalue / zoom_factor);
  }

  static int AdjustInt(int value, const ComputedStyle& style) {
    float zoom_factor = style.EffectiveZoom();
    if (zoom_factor == 1) {
      return value;
    }
    return AdjustInt(value, zoom_factor);
  }

  static float AdjustFloat(float value, const ComputedStyle& style) {
    return value / style.EffectiveZoom();
  }

  static LayoutUnit AdjustLayoutUnit(LayoutUnit value,
                                     const ComputedStyle& style) {
    return LayoutUnit(value / style.EffectiveZoom());
  }

  static void AdjustQuadMaybeExcludingCSSZoom(
      gfx::QuadF& quad,
      const LayoutObject& layout_object) {
    float zoom = GetAbsoluteZoom(layout_object);
    if (zoom != 1) {
      quad.Scale(1 / zoom, 1 / zoom);
    }
  }

  static void AdjustRectMaybeExcludingCSSZoom(
      gfx::RectF& rect,
      const LayoutObject& layout_object) {
    float zoom = GetAbsoluteZoom(layout_object);
    if (zoom != 1) {
      rect.Scale(1 / zoom, 1 / zoom);
    }
  }

 private:
  // css_primitive_value.h's RoundForImpreciseConversion<int>(): the value
  // rounded when it is within a hundredth of an integer, as a conversion
  // through a float is not exact, and otherwise truncated.
  static int RoundForImpreciseConversion(double value) {
    // We need this to fix truncation issues when converting from a float to
    // an int.
    value += (value < 0) ? -0.01 : +0.01;
    return ((value > std::numeric_limits<int>::max()) ||
            (value < std::numeric_limits<int>::min()))
               ? 0
               : static_cast<int>(value);
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_ADJUST_FOR_ABSOLUTE_ZOOM_H_
