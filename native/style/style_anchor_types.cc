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
// Copyright 2017 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/style/default_anchor_data.h
// Upstream: third_party/blink/renderer/core/style/position_area.cc
// Upstream: third_party/blink/renderer/core/style/position_try_fallbacks.h

#include "mitto/style/style_anchor_types.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

namespace {

// The keywords of a side: for the side alone, and for what lies from the center
// to it.
struct SideKeywords {
  PositionAreaRegion side;
  bool is_start;
  CssValueId keyword;
  CssValueId span_keyword;
};

constexpr SideKeywords kSides[] = {
    {PositionAreaRegion::kStart, true, CssValueId::kStart,
     CssValueId::kSpanStart},
    {PositionAreaRegion::kEnd, false, CssValueId::kEnd, CssValueId::kSpanEnd},
    {PositionAreaRegion::kSelfStart, true, CssValueId::kSelfStart,
     CssValueId::kSpanSelfStart},
    {PositionAreaRegion::kSelfEnd, false, CssValueId::kSelfEnd,
     CssValueId::kSpanSelfEnd},
    {PositionAreaRegion::kInlineStart, true, CssValueId::kInlineStart,
     CssValueId::kSpanInlineStart},
    {PositionAreaRegion::kInlineEnd, false, CssValueId::kInlineEnd,
     CssValueId::kSpanInlineEnd},
    {PositionAreaRegion::kSelfInlineStart, true, CssValueId::kSelfInlineStart,
     CssValueId::kSpanSelfInlineStart},
    {PositionAreaRegion::kSelfInlineEnd, false, CssValueId::kSelfInlineEnd,
     CssValueId::kSpanSelfInlineEnd},
    {PositionAreaRegion::kBlockStart, true, CssValueId::kBlockStart,
     CssValueId::kSpanBlockStart},
    {PositionAreaRegion::kBlockEnd, false, CssValueId::kBlockEnd,
     CssValueId::kSpanBlockEnd},
    {PositionAreaRegion::kSelfBlockStart, true, CssValueId::kSelfBlockStart,
     CssValueId::kSpanSelfBlockStart},
    {PositionAreaRegion::kSelfBlockEnd, false, CssValueId::kSelfBlockEnd,
     CssValueId::kSpanSelfBlockEnd},
    {PositionAreaRegion::kTop, true, CssValueId::kTop, CssValueId::kSpanTop},
    {PositionAreaRegion::kBottom, false, CssValueId::kBottom,
     CssValueId::kSpanBottom},
    {PositionAreaRegion::kLeft, true, CssValueId::kLeft, CssValueId::kSpanLeft},
    {PositionAreaRegion::kRight, false, CssValueId::kRight,
     CssValueId::kSpanRight},
    {PositionAreaRegion::kXStart, true, CssValueId::kXStart,
     CssValueId::kSpanXStart},
    {PositionAreaRegion::kXEnd, false, CssValueId::kXEnd,
     CssValueId::kSpanXEnd},
    {PositionAreaRegion::kYStart, true, CssValueId::kYStart,
     CssValueId::kSpanYStart},
    {PositionAreaRegion::kYEnd, false, CssValueId::kYEnd,
     CssValueId::kSpanYEnd},
    {PositionAreaRegion::kSelfXStart, true, CssValueId::kSelfXStart,
     CssValueId::kSpanSelfXStart},
    {PositionAreaRegion::kSelfXEnd, false, CssValueId::kSelfXEnd,
     CssValueId::kSpanSelfXEnd},
    {PositionAreaRegion::kSelfYStart, true, CssValueId::kSelfYStart,
     CssValueId::kSpanSelfYStart},
    {PositionAreaRegion::kSelfYEnd, false, CssValueId::kSelfYEnd,
     CssValueId::kSpanSelfYEnd},
};

enum class PhysicalAxis { kHorizontal, kVertical };

PhysicalAxis InlineAxisOf(WritingDirectionMode writing_direction) {
  return writing_direction.IsHorizontal() ? PhysicalAxis::kHorizontal
                                          : PhysicalAxis::kVertical;
}

PhysicalAxis Opposite(PhysicalAxis axis) {
  return axis == PhysicalAxis::kHorizontal ? PhysicalAxis::kVertical
                                           : PhysicalAxis::kHorizontal;
}

// PhysicalAxisFromSpan(): the axis that the regions of `span` can only be in,
// or none where that goes by the other span.
std::optional<PhysicalAxis> PhysicalAxisOf(
    const PositionArea::Span& span,
    WritingDirectionMode container_writing_direction,
    WritingDirectionMode self_writing_direction) {
  switch (span.start == PositionAreaRegion::kCenter ? span.end : span.start) {
    case PositionAreaRegion::kTop:
    case PositionAreaRegion::kBottom:
    case PositionAreaRegion::kYStart:
    case PositionAreaRegion::kYEnd:
    case PositionAreaRegion::kSelfYStart:
    case PositionAreaRegion::kSelfYEnd:
      return PhysicalAxis::kVertical;
    case PositionAreaRegion::kLeft:
    case PositionAreaRegion::kRight:
    case PositionAreaRegion::kXStart:
    case PositionAreaRegion::kXEnd:
    case PositionAreaRegion::kSelfXStart:
    case PositionAreaRegion::kSelfXEnd:
      return PhysicalAxis::kHorizontal;
    case PositionAreaRegion::kInlineStart:
    case PositionAreaRegion::kInlineEnd:
      return InlineAxisOf(container_writing_direction);
    case PositionAreaRegion::kSelfInlineStart:
    case PositionAreaRegion::kSelfInlineEnd:
      return InlineAxisOf(self_writing_direction);
    case PositionAreaRegion::kBlockStart:
    case PositionAreaRegion::kBlockEnd:
      return Opposite(InlineAxisOf(container_writing_direction));
    case PositionAreaRegion::kSelfBlockStart:
    case PositionAreaRegion::kSelfBlockEnd:
      return Opposite(InlineAxisOf(self_writing_direction));
    case PositionAreaRegion::kNone:
    case PositionAreaRegion::kAll:
    case PositionAreaRegion::kCenter:
    case PositionAreaRegion::kStart:
    case PositionAreaRegion::kEnd:
    case PositionAreaRegion::kSelfStart:
    case PositionAreaRegion::kSelfEnd:
    case PositionAreaRegion::kAny:
      return std::nullopt;
  }
}

PositionAreaRegion ToPhysicalRegion(
    PositionAreaRegion region,
    PhysicalAxis axis,
    WritingDirectionMode container_writing_direction,
    WritingDirectionMode self_writing_direction) {
  const bool is_horizontal = axis == PhysicalAxis::kHorizontal;
  // The side where `writing_direction` starts, or the one where it ends.
  const auto side = [&](WritingDirectionMode writing_direction, bool is_end) {
    if (is_horizontal) {
      return writing_direction.IsFlippedX() != is_end
                 ? PositionAreaRegion::kRight
                 : PositionAreaRegion::kLeft;
    }
    return writing_direction.IsFlippedY() != is_end
               ? PositionAreaRegion::kBottom
               : PositionAreaRegion::kTop;
  };
  switch (region) {
    case PositionAreaRegion::kCenter:
    case PositionAreaRegion::kTop:
    case PositionAreaRegion::kBottom:
    case PositionAreaRegion::kLeft:
    case PositionAreaRegion::kRight:
    case PositionAreaRegion::kAny:
      return region;
    case PositionAreaRegion::kStart:
    case PositionAreaRegion::kInlineStart:
    case PositionAreaRegion::kBlockStart:
    case PositionAreaRegion::kXStart:
    case PositionAreaRegion::kYStart:
      return side(container_writing_direction, /*is_end=*/false);
    case PositionAreaRegion::kEnd:
    case PositionAreaRegion::kInlineEnd:
    case PositionAreaRegion::kBlockEnd:
    case PositionAreaRegion::kXEnd:
    case PositionAreaRegion::kYEnd:
      return side(container_writing_direction, /*is_end=*/true);
    case PositionAreaRegion::kSelfStart:
    case PositionAreaRegion::kSelfInlineStart:
    case PositionAreaRegion::kSelfBlockStart:
    case PositionAreaRegion::kSelfXStart:
    case PositionAreaRegion::kSelfYStart:
      return side(self_writing_direction, /*is_end=*/false);
    case PositionAreaRegion::kSelfEnd:
    case PositionAreaRegion::kSelfInlineEnd:
    case PositionAreaRegion::kSelfBlockEnd:
    case PositionAreaRegion::kSelfXEnd:
    case PositionAreaRegion::kSelfYEnd:
      return side(self_writing_direction, /*is_end=*/true);
    case PositionAreaRegion::kNone:
    case PositionAreaRegion::kAll:
      NOTREACHED();
  }
}

// `span` in `axis`, with the side on the left or at the top first.
PositionArea::Span ToPhysicalSpan(
    const PositionArea::Span& span,
    PhysicalAxis axis,
    WritingDirectionMode container_writing_direction,
    WritingDirectionMode self_writing_direction) {
  const bool is_horizontal = axis == PhysicalAxis::kHorizontal;
  const PositionAreaRegion first =
      is_horizontal ? PositionAreaRegion::kLeft : PositionAreaRegion::kTop;
  const PositionAreaRegion last =
      is_horizontal ? PositionAreaRegion::kRight : PositionAreaRegion::kBottom;
  if (span.start == PositionAreaRegion::kAll) {
    return {first, last};
  }
  PositionArea::Span physical = {
      ToPhysicalRegion(span.start, axis, container_writing_direction,
                       self_writing_direction),
      ToPhysicalRegion(span.end, axis, container_writing_direction,
                       self_writing_direction)};
  if (physical.start == last || physical.end == first) {
    std::swap(physical.start, physical.end);
  }
  return physical;
}

// The alignment in the axis of a physical `span`, for its first side and for
// the other one.
std::pair<ItemPosition, ItemPosition> AlignmentIn(
    const PositionArea::Span& span) {
  // All of an axis is around the anchor's center.
  if (span.start != PositionAreaRegion::kCenter &&
      span.end != PositionAreaRegion::kCenter && span.start != span.end) {
    return {ItemPosition::kAnchorCenter, ItemPosition::kAnchorCenter};
  }
  if (span.start == PositionAreaRegion::kCenter &&
      span.end == PositionAreaRegion::kCenter) {
    return {ItemPosition::kCenter, ItemPosition::kCenter};
  }
  const bool is_before_anchor = span.start == PositionAreaRegion::kTop ||
                                span.start == PositionAreaRegion::kLeft;
  return is_before_anchor ? std::pair(ItemPosition::kEnd, ItemPosition::kStart)
                          : std::pair(ItemPosition::kStart, ItemPosition::kEnd);
}

}  // namespace

StyleNameList::StyleNameList(std::vector<std::u16string> names,
                             StyleTreeId tree)
    : names_(std::move(names)), tree_(tree) {}
StyleNameList::~StyleNameList() = default;

StyleNameScope::StyleNameScope() = default;
StyleNameScope::StyleNameScope(StyleTreeId tree)
    : type_(Type::kAll), tree_(tree) {}
StyleNameScope::StyleNameScope(std::vector<std::u16string> names,
                               StyleTreeId tree)
    : type_(Type::kNames), names_(std::move(names)), tree_(tree) {}
StyleNameScope::StyleNameScope(const StyleNameScope&) = default;
StyleNameScope::StyleNameScope(StyleNameScope&&) = default;
StyleNameScope& StyleNameScope::operator=(const StyleNameScope&) = default;
StyleNameScope& StyleNameScope::operator=(StyleNameScope&&) = default;
StyleNameScope::~StyleNameScope() = default;

bool StyleNameScope::Contains(const ScopedCssName& name) const {
  switch (type_) {
    case Type::kNone:
      return false;
    case Type::kAll:
      return name.tree == tree_;
    case Type::kNames:
      return name.tree == tree_ && std::ranges::contains(names_, name.name);
  }
}

StyleKeywordOrName::StyleKeywordOrName(CssValueId keyword)
    : keyword_(keyword) {}
StyleKeywordOrName::StyleKeywordOrName(ScopedCssName name)
    : name_(std::move(name)) {}
StyleKeywordOrName::StyleKeywordOrName(const StyleKeywordOrName&) = default;
StyleKeywordOrName::StyleKeywordOrName(StyleKeywordOrName&&) = default;
StyleKeywordOrName& StyleKeywordOrName::operator=(const StyleKeywordOrName&) =
    default;
StyleKeywordOrName& StyleKeywordOrName::operator=(StyleKeywordOrName&&) =
    default;
StyleKeywordOrName::~StyleKeywordOrName() = default;

StyleViewTransitionName::StyleViewTransitionName() = default;
StyleViewTransitionName::StyleViewTransitionName(ScopedCssName name)
    : name_(std::move(name)) {}
StyleViewTransitionName::~StyleViewTransitionName() = default;

// static
PositionArea::Span PositionArea::Span::FromKeyword(CssValueId keyword) {
  switch (keyword) {
    case CssValueId::kSpanAll:
      return {PositionAreaRegion::kAll, PositionAreaRegion::kAll};
    case CssValueId::kCenter:
      return {PositionAreaRegion::kCenter, PositionAreaRegion::kCenter};
    case CssValueId::kAny:
      return {PositionAreaRegion::kAny, PositionAreaRegion::kAny};
    default:
      break;
  }
  const auto* const row =
      std::ranges::find_if(kSides, [keyword](const SideKeywords& side) {
        return side.keyword == keyword || side.span_keyword == keyword;
      });
  CHECK(row != std::end(kSides));
  if (row->keyword == keyword) {
    return {row->side, row->side};
  }
  return row->is_start ? Span{row->side, PositionAreaRegion::kCenter}
                       : Span{PositionAreaRegion::kCenter, row->side};
}

CssValueId PositionArea::Span::ToKeyword() const {
  if (start == end) {
    switch (start) {
      case PositionAreaRegion::kAll:
        return CssValueId::kSpanAll;
      case PositionAreaRegion::kCenter:
        return CssValueId::kCenter;
      case PositionAreaRegion::kAny:
        return CssValueId::kAny;
      default:
        break;
    }
  }
  const PositionAreaRegion side =
      start == PositionAreaRegion::kCenter ? end : start;
  const auto* const row = std::ranges::find(kSides, side, &SideKeywords::side);
  CHECK(row != std::end(kSides));
  return start == end ? row->keyword : row->span_keyword;
}

bool PositionArea::Matches(const PositionArea& other) const {
  const auto matches = [](const Span& a, const Span& b) {
    return a == b || a.start == PositionAreaRegion::kAny ||
           b.start == PositionAreaRegion::kAny;
  };
  return matches(first_, other.first_) && matches(second_, other.second_);
}

PositionArea PositionArea::ToPhysical(
    WritingDirectionMode container_writing_direction,
    WritingDirectionMode self_writing_direction) const {
  if (IsNone()) {
    return *this;
  }
  std::optional<PhysicalAxis> first_axis = PhysicalAxisOf(
      first_, container_writing_direction, self_writing_direction);
  const std::optional<PhysicalAxis> second_axis = PhysicalAxisOf(
      second_, container_writing_direction, self_writing_direction);
  if (!first_axis && second_axis) {
    first_axis = Opposite(*second_axis);
  }
  if (!first_axis) {
    // The first one is the block axis then, of the box itself where a span
    // says `self` without an axis.
    const auto is_self = [](PositionAreaRegion region) {
      return region == PositionAreaRegion::kSelfStart ||
             region == PositionAreaRegion::kSelfEnd;
    };
    const bool is_of_self = is_self(first_.start) || is_self(first_.end) ||
                            is_self(second_.start) || is_self(second_.end);
    first_axis = Opposite(InlineAxisOf(
        is_of_self ? self_writing_direction : container_writing_direction));
  }
  CHECK(first_axis != second_axis);

  const Span first = ToPhysicalSpan(
      first_, *first_axis, container_writing_direction, self_writing_direction);
  const Span second =
      ToPhysicalSpan(second_, Opposite(*first_axis),
                     container_writing_direction, self_writing_direction);
  return first_axis == PhysicalAxis::kVertical ? PositionArea(first, second)
                                               : PositionArea(second, first);
}

std::pair<StyleSelfAlignmentData, StyleSelfAlignmentData>
PositionArea::AlignJustifySelfFromPhysical(
    WritingDirectionMode container_writing_direction) const {
  const auto [align, align_reverse] = AlignmentIn(first_);
  const auto [justify, justify_reverse] = AlignmentIn(second_);
  const PhysicalToLogical<ItemPosition> logical(container_writing_direction,
                                                align, justify_reverse,
                                                align_reverse, justify);
  return {
      StyleSelfAlignmentData(logical.BlockStart(), OverflowAlignment::kDefault),
      StyleSelfAlignmentData(logical.InlineStart(),
                             OverflowAlignment::kDefault)};
}

DefaultAnchorData::DefaultAnchorData(StyleKeywordOrName position_anchor,
                                     PositionArea position_area)
    : position_anchor_(std::move(position_anchor)),
      position_area_(position_area) {}
DefaultAnchorData::DefaultAnchorData(const DefaultAnchorData&) = default;
DefaultAnchorData::DefaultAnchorData(DefaultAnchorData&&) = default;
DefaultAnchorData& DefaultAnchorData::operator=(const DefaultAnchorData&) =
    default;
DefaultAnchorData& DefaultAnchorData::operator=(DefaultAnchorData&&) = default;
DefaultAnchorData::~DefaultAnchorData() = default;

DefaultAnchorData::Type DefaultAnchorData::GetType() const {
  switch (position_anchor_.Keyword()) {
    case CssValueId::kInvalid:
      return Type::kName;
    case CssValueId::kNone:
      return Type::kNone;
    case CssValueId::kAuto:
      return Type::kAuto;
    case CssValueId::kNormal:
      return position_area_.IsNone() ? Type::kNone : Type::kAuto;
    default:
      NOTREACHED();
  }
}

PositionTryFallback::PositionTryFallback() = default;
PositionTryFallback::PositionTryFallback(const PositionTryFallback&) = default;
PositionTryFallback::PositionTryFallback(PositionTryFallback&&) = default;
PositionTryFallback& PositionTryFallback::operator=(
    const PositionTryFallback&) = default;
PositionTryFallback& PositionTryFallback::operator=(PositionTryFallback&&) =
    default;
PositionTryFallback::~PositionTryFallback() = default;

bool PositionTryFallback::Matches(const PositionTryFallback& other) const {
  return tactics == other.tactics && rule_name.name == other.rule_name.name &&
         position_area.Matches(other.position_area);
}

PositionTryFallbacks::PositionTryFallbacks(
    std::vector<PositionTryFallback> fallbacks)
    : fallbacks_(std::move(fallbacks)) {}
PositionTryFallbacks::~PositionTryFallbacks() = default;

}  // namespace mitto
