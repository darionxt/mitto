// Copyright 2024 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The functions of style_builder_functions.h for grids, the rules in gaps,
// anchors and what will change.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhand.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

#include <string>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/style_builder_functions.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/computed_value_table.h"
#include "mitto/style/css_property_bitset.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_builder_layout_converter.h"
#include "mitto/style/style_builder_table.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_will_change_data.h"

namespace mitto::style_builder_functions {

namespace {

// Takes the parent's computed value as if it were written here, if the zoom of
// the two differs. Says whether it did.
bool ApplyParentValueIfZoomChanged(CssPropertyId id,
                                   StyleResolverState& state) {
  const ComputedStyle& parent = state.parent_style();
  if (parent.EffectiveZoom() == state.builder().EffectiveZoom()) {
    return false;
  }
  ApplyValue(id, state,
             *LonghandValue(id, parent, CssValuePhase::kComputedValue));
  return true;
}

// Not snapped to the pixels of the screen, unlike the width of a rule that
// nothing sets.
GapDataList<int> InitialGapRuleWidth(const StyleResolverState& state) {
  constexpr int kMediumWidth = 3;
  return GapDataList<int>(
      static_cast<int>(kMediumWidth * state.builder().EffectiveZoom()));
}

}  // namespace

void ApplyInitialColumnRuleWidth(StyleResolverState& state) {
  state.builder().SetColumnRuleWidth(InitialGapRuleWidth(state));
}

void ApplyInheritColumnRuleWidth(StyleResolverState& state) {
  if (!ApplyParentValueIfZoomChanged(CssPropertyId::kColumnRuleWidth, state)) {
    state.builder().SetColumnRuleWidth(state.parent_style().ColumnRuleWidth());
  }
}

void ApplyInitialRowRuleWidth(StyleResolverState& state) {
  state.builder().SetRowRuleWidth(InitialGapRuleWidth(state));
}

void ApplyInheritRowRuleWidth(StyleResolverState& state) {
  if (!ApplyParentValueIfZoomChanged(CssPropertyId::kRowRuleWidth, state)) {
    state.builder().SetRowRuleWidth(state.parent_style().RowRuleWidth());
  }
}

void ApplyInheritGridTemplateColumns(StyleResolverState& state) {
  if (!ApplyParentValueIfZoomChanged(CssPropertyId::kGridTemplateColumns,
                                     state)) {
    state.builder().SetGridTemplateColumns(
        state.parent_style().SpecifiedGridTemplateColumns());
  }
}

void ApplyInheritGridTemplateRows(StyleResolverState& state) {
  if (!ApplyParentValueIfZoomChanged(CssPropertyId::kGridTemplateRows, state)) {
    state.builder().SetGridTemplateRows(
        state.parent_style().SpecifiedGridTemplateRows());
  }
}

void ApplyInitialPositionAnchor(StyleResolverState& state) {
  state.builder().ResetPositionAnchor();
}

void ApplyInheritPositionAnchor(StyleResolverState& state) {
  state.builder().SetPositionAnchor(state.parent_style().PositionAnchor());
}

void ApplyValuePositionAnchor(StyleResolverState& state,
                              const CssValue& value) {
  state.builder().SetPositionAnchor(
      style_builder_converter::ConvertPositionAnchor(state, value));
}

void ApplyInitialPositionArea(StyleResolverState& state) {
  state.builder().ResetPositionArea();
}

void ApplyInheritPositionArea(StyleResolverState& state) {
  state.builder().SetPositionArea(state.parent_style().GetPositionArea());
}

void ApplyValuePositionArea(StyleResolverState& state, const CssValue& value) {
  state.builder().SetPositionArea(
      style_builder_converter::ConvertPositionArea(state, value));
}

void ApplyValuePositionTryFallbacks(StyleResolverState& state,
                                    const CssValue& value) {
  state.builder().SetPositionTryFallbacks(
      style_builder_converter::ConvertPositionTryFallbacks(state, value));
}

// Of a page, and no element has it.
void ApplyInitialSize(StyleResolverState& state) {}
void ApplyInheritSize(StyleResolverState& state) {}
void ApplyValueSize(StyleResolverState& state, const CssValue& value) {}

void ApplyInitialWillChange(StyleResolverState& state) {
  state.builder().SetWillChange(nullptr);
  state.builder().SetSubtreeWillChangeContents(
      state.parent_style().SubtreeWillChangeContents());
}

void ApplyInheritWillChange(StyleResolverState& state) {
  state.builder().SetWillChange(
      base::WrapRefCounted(state.parent_style().WillChange()));
  state.builder().SetSubtreeWillChangeContents(
      state.parent_style().SubtreeWillChangeContents());
}

void ApplyValueWillChange(StyleResolverState& state, const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    ApplyInitialWillChange(state);
    return;
  }
  std::vector<std::u16string> values;
  CssPropertyBitset longhands;
  bool has_contents = false;
  for (const scoped_refptr<const CssValue>& item : *list) {
    const auto* const name = DynamicTo<CssCustomIdentValue>(item.get());
    if (!name) {
      has_contents |=
          To<CssIdentifierValue>(*item).value_id() == CssValueId::kContents;
      values.push_back(item->CssText());
      continue;
    }
    values.push_back(name->Value());
    const CssPropertyId id = ResolveCssPropertyId(
        UnresolvedCssPropertyId(name->Value(), state.features()));
    if (id == CssPropertyId::kInvalid || id == CssPropertyId::kVariable) {
      continue;
    }
    const StylePropertyShorthand shorthand =
        ShorthandForProperty(id, state.features());
    if (shorthand.longhands.empty()) {
      longhands.Set(id);
    }
    for (const CssPropertyId longhand : shorthand.longhands) {
      longhands.Set(longhand);
    }
  }
  state.builder().SetWillChange(
      base::MakeRefCounted<StyleWillChangeData>(std::move(values), longhands));
  state.builder().SetSubtreeWillChangeContents(
      has_contents || state.parent_style().SubtreeWillChangeContents());
}

}  // namespace mitto::style_builder_functions
