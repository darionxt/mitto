// This file is part of the theme implementation for form controls in WebCore.
//
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Computer, Inc.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// What the theme of form controls does to the style of one: which look a
// control has, and what comes with that look. Windows' theme is the same as the
// default one here.
//
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc

#ifndef MITTO_DOM_LAYOUT_THEME_H_
#define MITTO_DOM_LAYOUT_THEME_H_

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

class ComputedStyleBuilder;
class Element;

// LayoutTheme::AdjustStyle(), for a style with an `appearance`. `context` is
// that of `element`.
void AdjustForTheme(const Element& element,
                    const StyleResolverState::ElementContext& context,
                    const bindings::RuntimeFeatureSet& features,
                    ComputedStyleBuilder& builder);

// The size that the theme gives the thumb of a slider.
void AdjustSliderThumbSize(ComputedStyleBuilder& builder);

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_THEME_H_
