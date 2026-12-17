// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The properties that the declarations of a rule set.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_expansion.h
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_expansion-inl.h
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_expansion.cc

#ifndef MITTO_STYLE_CASCADE_EXPANSION_H_
#define MITTO_STYLE_CASCADE_EXPANSION_H_

#include <stddef.h>

#include "base/containers/span.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/style/cascade_priority.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/match_result.h"

namespace mitto {

// How many rules, and declarations of a rule, a CascadePriority can tell apart.
// Those of a rule with more, and the rules after, are left out.
inline constexpr size_t kMaxCascadeIndex = 0xFFFF;

// What a property must have to apply where `filter` is. A custom property
// applies everywhere.
CssProperty::Flags FlagsForPropertyFilter(ValidPropertyFilter filter);

// Whether `all` sets the longhand. A surrogate is not among them, as the
// property that it stands for is.
bool IsInAllExpansion(CssPropertyId id,
                      const bindings::RuntimeFeatureSet& features);

// Calls `add` with each property that `matched` sets and its priority: those of
// a shorthand are longhands since they were parsed, and `all` sets every one
// but custom properties, direction and unicode-bidi. `rule_index` is the place
// of `matched` in its MatchResult. Surrogates come as they are written.
template <typename Add>
void ExpandCascade(const MatchedProperties& matched,
                   size_t rule_index,
                   const bindings::RuntimeFeatureSet& features,
                   Add add) {
  const base::span<const CssPropertyValue> properties =
      matched.properties->Properties();
  if (properties.size() > kMaxCascadeIndex + 1 ||
      rule_index > kMaxCascadeIndex) {
    return;
  }
  const CssProperty::Flags wanted =
      FlagsForPropertyFilter(matched.property_filter);
  // No link is visited, so nothing reads the colors of one that is.
  const auto applies = [wanted](const CssPropertyRef& property) {
    return property.Get().Has(wanted) &&
           !property.Get().Has(CssProperty::kVisited);
  };
  for (size_t i = 0; i < properties.size(); ++i) {
    const CssPropertyValue& declaration = properties[i];
    const CascadePriority priority({
        .origin = matched.origin,
        .is_important = declaration.IsImportant(),
        .tree_order = matched.tree_order,
        .is_inline_style = matched.is_inline_style,
        .is_try_style = matched.is_try_style,
        .is_try_tactics_style = matched.is_try_tactics_style,
        .layer_order = matched.layer_order,
        .rule_index = static_cast<uint16_t>(rule_index),
        .declaration_index = static_cast<uint16_t>(i),
    });
    if (declaration.PropertyId() == CssPropertyId::kAll) {
      for (int number = kFirstCssPropertyId; number <= kLastCssPropertyId;
           ++number) {
        const CssPropertyId id = static_cast<CssPropertyId>(number);
        if (IsInAllExpansion(id, features) && applies(CssPropertyRef(id))) {
          add(CssPropertyRef(id), priority);
        }
      }
      continue;
    }
    const CssPropertyRef property =
        declaration.PropertyId() == CssPropertyId::kVariable
            ? CssPropertyRef(declaration.name().custom_property_name())
            : CssPropertyRef(declaration.PropertyId());
    if (applies(property)) {
      add(property, priority);
    }
  }
}

}  // namespace mitto

#endif  // MITTO_STYLE_CASCADE_EXPANSION_H_
