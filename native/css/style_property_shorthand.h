// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// The shorthands: the longhands that each one sets, and the shorthands that
// set a longhand, from tables that the style generator writes.
//
// Upstream: third_party/blink/renderer/build/scripts/core/css/templates/style_property_shorthand.h.tmpl
// Upstream: third_party/blink/renderer/build/scripts/core/css/templates/style_property_shorthand.cc.tmpl
// Upstream: third_party/blink/renderer/core/css/style_property_shorthand_custom.cc

#ifndef MITTO_CSS_STYLE_PROPERTY_SHORTHAND_H_
#define MITTO_CSS_STYLE_PROPERTY_SHORTHAND_H_

#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property_id.h"

namespace mitto {

struct StylePropertyShorthand {
  CssPropertyId id = CssPropertyId::kInvalid;
  // In the order that CSS gives them, without those whose feature is off. It
  // is empty if `id` is not a shorthand. The spans here point to static tables.
  RAW_PTR_EXCLUSION base::span<const CssPropertyId> longhands;
};

StylePropertyShorthand ShorthandForProperty(
    CssPropertyId id,
    const bindings::RuntimeFeatureSet& features);

// `transition` with transition-property last, so that the others take their
// keywords before it takes any name.
StylePropertyShorthand TransitionShorthandForParsing();

// The shorthands that set the longhand `id`, in CSSOM's preferred order:
// https://drafts.csswg.org/cssom/#concept-shorthands-preferred-order
std::vector<StylePropertyShorthand> MatchingShorthandsForLonghand(
    CssPropertyId id,
    const bindings::RuntimeFeatureSet& features);

// What the style generator writes of one shorthand: its longhands for each set
// of `features` that is on, whose bits the index holds.
struct StylePropertyShorthandInfo {
  RAW_PTR_EXCLUSION base::span<const base::span<const CssPropertyId>>
      expansions;
  RAW_PTR_EXCLUSION base::span<const bindings::RuntimeFeature> features;
};

// By ID, from the first shorthand, up to the last property.
base::span<const StylePropertyShorthandInfo> StylePropertyShorthandTable();
// By ID, from the first property, up to the last longhand.
base::span<const base::span<const CssPropertyId>> ShorthandsOfLonghands();

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_PROPERTY_SHORTHAND_H_
