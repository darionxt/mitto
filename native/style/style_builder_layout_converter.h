// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// Copyright (C) 2013 Google Inc. All rights reserved.
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What the values of alignment, grids, gaps, anchors, scrolling, animations and
// view transitions are in a computed style. Each function takes the values that
// its properties parse to, and no keyword that every property has.
//
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.h
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc

#ifndef MITTO_STYLE_STYLE_BUILDER_LAYOUT_CONVERTER_H_
#define MITTO_STYLE_STYLE_BUILDER_LAYOUT_CONVERTER_H_

#include <optional>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/style_alignment_data.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_animation_data.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_grid_types.h"
#include "mitto/style/style_scroll_types.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

class StyleResolverState;

}  // namespace mitto

namespace mitto::style_builder_converter {

// Alignment.

StyleContentAlignmentData ConvertContentAlignmentData(StyleResolverState& state,
                                                      const CssValue& value);
StyleFlexWrapData ConvertFlexWrapData(StyleResolverState& state,
                                      const CssValue& value);
StyleSelfAlignmentData ConvertSelfOrDefaultAlignmentData(
    StyleResolverState& state,
    const CssValue& value);

// Whether it centers.
bool ConvertInternalAlignContentBlock(StyleResolverState& state,
                                      const CssValue& value);

// Grids.

GridAutoFlow ConvertGridAutoFlow(StyleResolverState& state,
                                 const CssValue& value);
GridPosition ConvertGridPosition(StyleResolverState& state,
                                 const CssValue& value);
// Null for none, as the next.
scoped_refptr<const ComputedGridTemplateAreas> ConvertGridTemplateAreas(
    StyleResolverState& state,
    const CssValue& value);
scoped_refptr<const ComputedGridTrackList> ConvertGridTrackList(
    StyleResolverState& state,
    const CssValue& value);
// Without names and repeat().
GridTrackList ConvertGridTrackSizeList(StyleResolverState& state,
                                       const CssValue& value);

// Gaps and the rules in them.

// Nullopt for normal.
std::optional<Length> ConvertGapLength(StyleResolverState& state,
                                       const CssValue& value);
Length ConvertGapDecorationInsetLength(StyleResolverState& state,
                                       const CssValue& value);
GapDataList<StyleColor> ConvertGapDecorationColorDataList(
    StyleResolverState& state,
    const CssValue& value);
GapDataList<EBorderStyle> ConvertGapDecorationStyleDataList(
    StyleResolverState& state,
    const CssValue& value);
GapDataList<int> ConvertGapDecorationWidthDataList(StyleResolverState& state,
                                                   const CssValue& value);

// Anchors.

// Null for none.
scoped_refptr<const StyleNameList> ConvertAnchorName(StyleResolverState& state,
                                                     const CssValue& value);
StyleNameScope ConvertAnchorScope(StyleResolverState& state,
                                  const CssValue& value);
StyleKeywordOrName ConvertPositionAnchor(StyleResolverState& state,
                                         const CssValue& value);
// `allow_any_keyword` is for a container query, in which one keyword alone says
// nothing about the other axis.
PositionArea ConvertPositionArea(const CssValue& value,
                                 bool allow_any_keyword = false);
// ConvertSinglePositionTryFallback(): `tree` is that of the sheet with the
// value.
PositionTryFallback ConvertPositionTryFallback(const CssValue& value,
                                               StyleTreeId tree,
                                               bool allow_any_keyword = false);
// Null for none.
scoped_refptr<const PositionTryFallbacks> ConvertPositionTryFallbacks(
    StyleResolverState& state,
    const CssValue& value);

PositionVisibility ConvertPositionVisibility(StyleResolverState& state,
                                             const CssValue& value);

// Containers and pages.

// Empty for none.
std::vector<std::u16string> ConvertContainerName(StyleResolverState& state,
                                                 const CssValue& value);
// Nullopt for auto.
std::optional<std::u16string> ConvertPage(StyleResolverState& state,
                                          const CssValue& value);

// Scrolling and its timelines.

ScrollbarGutter ConvertScrollbarGutter(StyleResolverState& state,
                                       const CssValue& value);
// The computed value, or null for none.
scoped_refptr<const CssValue> ConvertScrollMarkerGroup(
    StyleResolverState& state,
    const CssValue& value);
ScrollSnapAlign ConvertSnapAlign(StyleResolverState& state,
                                 const CssValue& value);
ScrollSnapType ConvertSnapType(StyleResolverState& state,
                               const CssValue& value);
// Null for none.
scoped_refptr<const StyleNameList> ConvertScrollTimelineName(
    StyleResolverState& state,
    const CssValue& value);
StyleNameScope ConvertTimelineScope(StyleResolverState& state,
                                    const CssValue& value);
StyleNameScope ConvertTriggerScope(StyleResolverState& state,
                                   const CssValue& value);
// Of scroll-timeline-axis too.
std::vector<TimelineAxis> ConvertViewTimelineAxis(StyleResolverState& state,
                                                  const CssValue& value);
std::vector<TimelineInset> ConvertViewTimelineInset(StyleResolverState& state,
                                                    const CssValue& value);
// Null for none.
scoped_refptr<const StyleNameList> ConvertViewTimelineName(
    StyleResolverState& state,
    const CssValue& value);

// Animations and transitions.

// `value` is a list, and so is the answer.
scoped_refptr<const CssValue> ConvertAnimationPart(
    StyleResolverState& state,
    StyleAnimationData::Part part,
    const CssValue& value);

// `data` with the part of `parent_data`, as StyleAnimationData::WithInherited()
// gives it. Where the zoom is not the parent's and no zoom check applied the
// parent's value again, Blink copies the parent's zoomed lengths, which this
// style's zoom then unzooms, so the lengths of timelines and ranges change by
// the ratio.
scoped_refptr<const StyleAnimationData> InheritedAnimationData(
    StyleResolverState& state,
    const StyleAnimationData* data,
    StyleAnimationData::Part part,
    const StyleAnimationData* parent_data);

// In seconds, or nullopt for normal.
std::optional<double> ConvertInterestDelayValue(StyleResolverState& state,
                                                const CssValue& value);

// View transitions.

// Null for none.
scoped_refptr<const StyleNameList> ConvertViewTransitionClass(
    StyleResolverState& state,
    const CssValue& value);
StyleKeywordOrName ConvertViewTransitionGroup(StyleResolverState& state,
                                              const CssValue& value);
// The computed value, or null for none.
scoped_refptr<const StyleViewTransitionName> ConvertViewTransitionName(
    StyleResolverState& state,
    const CssValue& value);

}  // namespace mitto::style_builder_converter

#endif  // MITTO_STYLE_STYLE_BUILDER_LAYOUT_CONVERTER_H_
