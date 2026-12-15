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

#include "mitto/css/style_property_shorthand.h"

#include <stddef.h>

#include "mitto/css/css_property.h"

namespace mitto {

StylePropertyShorthand ShorthandForProperty(
    CssPropertyId id,
    const bindings::RuntimeFeatureSet& features) {
  const base::span<const StylePropertyShorthandInfo> table =
      StylePropertyShorthandTable();
  const size_t first = kLastCssPropertyId + 1 - table.size();
  const size_t index = static_cast<size_t>(id);
  if (index < first || index > static_cast<size_t>(kLastCssPropertyId)) {
    return {id, {}};
  }
  const StylePropertyShorthandInfo& info = table[index - first];
  size_t enabled = 0;
  for (size_t i = 0; i < info.features.size(); ++i) {
    if (features.IsEnabled(info.features[i])) {
      enabled |= size_t{1} << i;
    }
  }
  return {id, info.expansions[enabled]};
}

StylePropertyShorthand TransitionShorthandForParsing() {
  static constexpr CssPropertyId kLonghands[] = {
      CssPropertyId::kTransitionBehavior,
      CssPropertyId::kTransitionDuration,
      CssPropertyId::kTransitionTimingFunction,
      CssPropertyId::kTransitionDelay,
      CssPropertyId::kTransitionProperty,
  };
  return {CssPropertyId::kTransition, kLonghands};
}

std::vector<StylePropertyShorthand> MatchingShorthandsForLonghand(
    CssPropertyId id,
    const bindings::RuntimeFeatureSet& features) {
  std::vector<StylePropertyShorthand> matching;
  const base::span<const base::span<const CssPropertyId>> table =
      ShorthandsOfLonghands();
  const size_t index = static_cast<size_t>(id);
  if (index < kFirstCssPropertyId ||
      index - kFirstCssPropertyId >= table.size()) {
    return matching;
  }
  for (const CssPropertyId shorthand : table[index - kFirstCssPropertyId]) {
    if (CssProperty::Get(shorthand).IsWebExposed(features)) {
      matching.push_back(ShorthandForProperty(shorthand, features));
    }
  }
  return matching;
}

}  // namespace mitto
