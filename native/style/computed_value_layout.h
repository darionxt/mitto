// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The computed values of alignment, grids, gaps, anchors, scrolling, animations
// and view transitions.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#ifndef MITTO_STYLE_COMPUTED_VALUE_LAYOUT_H_
#define MITTO_STYLE_COMPUTED_VALUE_LAYOUT_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/length.h"
#include "mitto/style/style_alignment_data.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_animation_data.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_grid_types.h"
#include "mitto/style/style_scroll_types.h"

namespace mitto {

class ComputedStyle;
class StyleWillChangeData;

namespace computed_value_conversion {

// Alignment.
scoped_refptr<const CssValue> ValueOf(const StyleContentAlignmentData& data,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleFlexWrapData& data,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleSelfAlignmentData& data,
                                      const ComputedStyle& style);

// The sizes of gaps: a length, or normal.
scoped_refptr<const CssValue> ValueOf(const std::optional<Length>& gap,
                                      const ComputedStyle& style);

// Containers and pages. The flags are those of the enums in
// computed_style_constants.h.
scoped_refptr<const CssValue> ContainerTypeValue(unsigned container_type,
                                                 const ComputedStyle& style);
scoped_refptr<const CssValue> ContainmentValue(unsigned containment,
                                               const ComputedStyle& style);
scoped_refptr<const CssValue> NameOrAuto(
    const std::optional<std::u16string>& name,
    const ComputedStyle& style);

// Grids. The size that layout gives a track is in ValueOfUsedGridTracks().
scoped_refptr<const CssValue> ValueOf(const ComputedGridTemplateAreas* areas,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const ComputedGridTrackList* list,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOfUsedGridTracks(
    const ComputedGridTrackList& list,
    const UsedGridTracks& tracks,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(GridAutoFlow flow,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const GridPosition& position,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const GridTrackList& list,
                                      const ComputedStyle& style);

// The rules in gaps.
scoped_refptr<const CssValue> ValueOf(const GapDataList<EBorderStyle>& styles,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const GapDataList<StyleColor>& colors,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const GapDataList<int>& widths,
                                      const ComputedStyle& style);

// Anchors and other names.
scoped_refptr<const CssValue> ValueOf(const PositionArea& area,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const PositionTryFallbacks* fallbacks,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(PositionVisibility visibility,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleKeywordOrName& value,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleNameList* names,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleNameScope& scope,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleViewTransitionName* name,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> SpaceSeparatedNames(
    const std::vector<std::u16string>& names,
    const ComputedStyle& style);
scoped_refptr<const CssValue> SpaceSeparatedNames(const StyleNameList* names,
                                                  const ComputedStyle& style);

// Scrolling.
scoped_refptr<const CssValue> ScrollbarGutterValue(unsigned gutter,
                                                   const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(TouchAction action,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const ScrollSnapAlign& align,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const ScrollSnapType& type,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const std::vector<TimelineAxis>& axes,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const std::vector<TimelineInset>& insets,
                                      const ComputedStyle& style);

// Animations.
scoped_refptr<const CssValue> AnimationPartValue(const StyleAnimationData* data,
                                                 StyleAnimationData::Part part);
// `seconds`, or normal.
scoped_refptr<const CssValue> TimeOrNormal(std::optional<double> seconds,
                                           const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleWillChangeData* will_change,
                                      const ComputedStyle& style);

}  // namespace computed_value_conversion

// The values of the shorthands whose longhands say more together than in a row.
// Each may be null, or an empty list, where the shorthand cannot say what they
// are.
namespace computed_value_functions {

scoped_refptr<const CssValue> ValueOfAnimationShorthand(
    const ComputedStyle& style);
// Of animation-range, and of the ranges of a timeline trigger.
scoped_refptr<const CssValue> ValueOfAnimationRangeShorthand(
    const ComputedStyle& style,
    StyleAnimationData::Part start_part,
    StyleAnimationData::Part end_part);
scoped_refptr<const CssValue> ValueOfColumnsShorthand(
    const ComputedStyle& style,
    CssValuePhase phase);
scoped_refptr<const CssValue> ValueOfContainerShorthand(
    const ComputedStyle& style,
    CssValuePhase phase);
scoped_refptr<const CssValue> ValueOfGridAreaShorthand(
    const ComputedStyle& style);
// Of grid-column and grid-row.
scoped_refptr<const CssValue> ValueOfGridLineShorthand(
    const GridPosition& start,
    const GridPosition& end,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOfGridTemplateShorthand(
    const ComputedStyle& style,
    const UsedLengths* used_lengths);
scoped_refptr<const CssValue> ValueOfPositionTryShorthand(
    const ComputedStyle& style);
// Of column-rule and row-rule.
scoped_refptr<const CssValue> ValueOfRuleShorthand(CssPropertyId width_property,
                                                   CssPropertyId style_property,
                                                   CssPropertyId color_property,
                                                   const ComputedStyle& style,
                                                   CssValuePhase phase);
scoped_refptr<const CssValue> ValueOfScrollTimelineShorthand(
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOfTimelineTriggerShorthand(
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOfTransitionShorthand(
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOfViewTimelineShorthand(
    const ComputedStyle& style);

// Those that older properties have for break-after and its like.
scoped_refptr<const CssValue> ValueOfPageBreak(EBreakBetween value);
scoped_refptr<const CssValue> ValueOfPageBreak(EBreakInside value);
scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakBetween value);
scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakInside value);

}  // namespace computed_value_functions

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_VALUE_LAYOUT_H_
