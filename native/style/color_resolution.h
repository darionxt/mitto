// Upstream: third_party/blink/renderer/core/css/css_color_mix_value.cc
// Upstream: third_party/blink/renderer/core/css/css_unresolved_color_value.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.h
// Upstream: third_party/blink/renderer/core/css/style_color.cc

#ifndef MITTO_STYLE_COLOR_RESOLUTION_H_
#define MITTO_STYLE_COLOR_RESOLUTION_H_

#include "base/memory/stack_allocated.h"
#include "mitto/style/style_color.h"
#include "mitto/style/system_colors.h"

namespace mitto {

class CssToLengthConversionData;
class CssValue;

// What a color's computed value depends on.
struct ColorContext {
  STACK_ALLOCATED();

 public:
  const CssToLengthConversionData& length_resolver;
  const TextLinkColors& text_link_colors;
  // The color scheme of the style.
  bool is_dark = false;
};

// The computed value of `value`, which parsed as a <color>.
// https://drafts.csswg.org/css-color/#resolving-color-values
StyleColor ResolveColorValue(const CssValue& value,
                             const ColorContext& context);

}  // namespace mitto

#endif  // MITTO_STYLE_COLOR_RESOLUTION_H_
