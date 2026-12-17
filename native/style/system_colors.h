// The colors of Windows, which a page names by a keyword, as Chrome has them
// with no contrast theme, and the other colors of Chrome's own style sheets.
//
// Upstream: third_party/blink/renderer/core/dom/text_link_colors.h
// Upstream: third_party/blink/renderer/core/dom/text_link_colors.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme_default.cc
// Upstream: ui/color/color_provider_utils.cc
// Upstream: ui/color/css_system_color_mixer.cc
// Upstream: ui/color/win/css_system_color_mixer_win.cc

#ifndef MITTO_STYLE_SYSTEM_COLORS_H_
#define MITTO_STYLE_SYSTEM_COLORS_H_

#include <optional>

#include "mitto/css/color.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

// What a property gets for `keyword`, a system color, a deprecated one or one
// of Chrome's own style sheets. DefaultSystemColor() has what a color that no
// element's style has gets.
Color SystemColor(CssValueId keyword, bool is_dark);

// -webkit-focus-ring-color.
Color FocusRingColor(bool is_dark);

// The colors that the attributes of a document's body element ask for.
struct TextLinkColors {
  std::optional<Color> text;
  std::optional<Color> link;
  std::optional<Color> active_link;

  // The same, or Chrome's where the attribute is not there.
  Color TextColor(bool is_dark) const;
  Color LinkColor(bool is_dark) const;
  Color ActiveLinkColor(bool is_dark) const;
};

}  // namespace mitto

#endif  // MITTO_STYLE_SYSTEM_COLORS_H_
