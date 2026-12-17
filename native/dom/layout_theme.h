// What the theme of form controls does to the style of one: which look a
// control has, and what comes with that look. Windows' theme is the same as the
// default one here.
//
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc

#ifndef MITTO_DOM_LAYOUT_THEME_H_
#define MITTO_DOM_LAYOUT_THEME_H_

#include "mitto/style/style_resolver_state.h"

namespace mitto {

class ComputedStyleBuilder;
class Element;

// LayoutTheme::AdjustStyle(), for a style with an `appearance`. `context` is
// that of `element`.
void AdjustForTheme(const Element& element,
                    const StyleResolverState::ElementContext& context,
                    ComputedStyleBuilder& builder);

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_THEME_H_
