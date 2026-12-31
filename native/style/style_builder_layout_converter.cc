// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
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
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc

#include "mitto/style/style_builder_layout_converter.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/css/computed_style_keywords.h"
#include "mitto/css/css_anchor_parsing.h"
#include "mitto/css/css_animation_values.h"
#include "mitto/css/css_content_distribution_value.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_grid_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_repeat_value.h"
#include "mitto/css/css_scoped_keyword_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto::style_builder_converter {

namespace {

bool IsKeyword(const CssValue& value, CssValueId keyword) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == keyword;
}

scoped_refptr<const CssValue> Keyword(CssValueId keyword) {
  return base::MakeRefCounted<CssIdentifierValue>(keyword);
}

// The value of a length in pixels without the zoom, as a computed value has it.
scoped_refptr<const CssValue> UnzoomedValue(StyleResolverState& state,
                                            const Length& length) {
  return CssValueOfLength(length, state.builder().EffectiveZoom());
}

// A list of names, or null for none.
scoped_refptr<const StyleNameList> ConvertNames(const StyleResolverState& state,
                                                const CssValue& value) {
  if (IsKeyword(value, CssValueId::kNone)) {
    return nullptr;
  }
  std::vector<std::u16string> names;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    if (const auto* const name = DynamicTo<CssCustomIdentValue>(item.get())) {
      names.push_back(name->Value());
    } else {
      DCHECK(IsKeyword(*item, CssValueId::kNone));
      names.emplace_back();
    }
  }
  return base::MakeRefCounted<StyleNameList>(std::move(names),
                                             state.ValueTreeId());
}

StyleNameScope ConvertNameScope(const StyleResolverState& state,
                                const CssValue& value) {
  if (IsKeyword(value, CssValueId::kAll) || CssScopedKeywordValue::Is(value)) {
    return StyleNameScope(state.ValueTreeId());
  }
  const scoped_refptr<const StyleNameList> names = ConvertNames(state, value);
  return names ? StyleNameScope(names->Names(), names->Tree())
               : StyleNameScope();
}

StyleKeywordOrName ConvertKeywordOrName(const StyleResolverState& state,
                                        const CssValue& value) {
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value)) {
    return StyleKeywordOrName(keyword->value_id());
  }
  return StyleKeywordOrName(
      ScopedCssName{.name = To<CssCustomIdentValue>(value).Value(),
                    .tree = state.ValueTreeId()});
}

// Grids.

Length ConvertGridTrackBreadth(StyleResolverState& state,
                               const CssValue& value) {
  const auto* const literal = DynamicTo<CssNumericLiteralValue>(&value);
  if (literal && literal->unit() == CssUnit::kFlex) {
    return Length::Flex(literal->DoubleValue());
  }
  if (IsKeyword(value, CssValueId::kMinContent)) {
    return Length::MinContent();
  }
  if (IsKeyword(value, CssValueId::kMaxContent)) {
    return Length::MaxContent();
  }
  return ConvertLengthOrAuto(state, value);
}

GridTrackSize ConvertGridTrackSize(StyleResolverState& state,
                                   const CssValue& value) {
  const auto* const function = DynamicTo<CssFunctionValue>(&value);
  if (!function) {
    return GridTrackSize(ConvertGridTrackBreadth(state, value));
  }
  if (function->FunctionType() == CssValueId::kFitContent) {
    return GridTrackSize::FitContent(
        ConvertGridTrackBreadth(state, function->First()));
  }
  CHECK_EQ(function->size(), 2u);
  return GridTrackSize(ConvertGridTrackBreadth(state, function->Item(0)),
                       ConvertGridTrackBreadth(state, function->Item(1)));
}

// Reads the items of a track list, in their order.
class GridTrackListConverter {
  STACK_ALLOCATED();

 public:
  GridTrackListConverter(StyleResolverState& state, ComputedGridTrackList& list)
      : state_(state), list_(list) {}

  void Add(const CssValue& value) {
    if (const auto* const repeat = DynamicTo<CssGridAutoRepeatValue>(&value)) {
      AddAutoRepeat(*repeat);
    } else if (const auto* const integer_repeat =
                   DynamicTo<CssGridIntegerRepeatValue>(&value)) {
      AddIntegerRepeat(*integer_repeat);
    } else if (CssGridLineNamesValue::Is(value)) {
      AddLineNames(value, NamedGridLine());
      if (list_.is_subgrid) {
        list_.track_list.AddLineRepeater(1);
      }
    } else {
      list_.track_list.AddRepeater({ConvertGridTrackSize(state_, value)});
      ++line_;
    }
  }

 private:
  // The names of `line`, each with what `line_kind` says of it.
  static void AddNames(const CssValue& names,
                       size_t line,
                       const NamedGridLine& line_kind,
                       NamedGridLinesMap& named_lines,
                       OrderedNamedGridLines& ordered_named_lines) {
    for (const scoped_refptr<const CssValue>& item : To<CssValueList>(names)) {
      NamedGridLine named_line = line_kind;
      named_line.name = To<CssCustomIdentValue>(*item).Value();
      named_lines[named_line.name].push_back(line);
      ordered_named_lines[line].push_back(std::move(named_line));
    }
  }

  // In a subgrid, names are all that there is of a line.
  void AddLineNames(const CssValue& names, const NamedGridLine& line_kind) {
    AddNames(names, line_, line_kind, list_.named_lines,
             list_.ordered_named_lines);
    if (list_.is_subgrid) {
      ++line_;
    }
  }

  void AddAutoRepeat(const CssGridAutoRepeatValue& repeat) {
    const GridTrackList::RepeatType type =
        repeat.AutoRepeatId() == CssValueId::kAutoFill
            ? GridTrackList::RepeatType::kAutoFill
            : GridTrackList::RepeatType::kAutoFit;
    std::vector<GridTrackSize> track_sizes;
    size_t line = 0;
    for (const scoped_refptr<const CssValue>& item : repeat) {
      if (!CssGridLineNamesValue::Is(*item)) {
        track_sizes.push_back(ConvertGridTrackSize(state_, *item));
        ++line;
        continue;
      }
      AddNames(*item, line, NamedGridLine(), list_.auto_repeat_named_lines,
               list_.auto_repeat_ordered_named_lines);
      if (list_.is_subgrid) {
        ++line;
      }
    }
    if (list_.is_subgrid) {
      list_.track_list.AddLineRepeater(line, type);
    } else {
      list_.track_list.AddRepeater(std::move(track_sizes), type);
    }
    list_.auto_repeat_insertion_point = line_++;
  }

  void AddIntegerRepeat(const CssGridIntegerRepeatValue& repeat) {
    const size_t repetitions = repeat.ClampRepetitions(
        ComputeInteger(repeat.Repetitions(), state_.LengthConversionData()));
    NamedGridLine line_kind;
    line_kind.is_in_repeat = true;
    for (size_t i = 0; i < repetitions; ++i) {
      line_kind.is_first_repeat = i == 0;
      for (const scoped_refptr<const CssValue>& item : repeat) {
        if (CssGridLineNamesValue::Is(*item)) {
          AddLineNames(*item, line_kind);
        } else {
          ++line_;
        }
      }
    }
    if (list_.is_subgrid) {
      list_.track_list.AddLineRepeater(
          repeat.size(), GridTrackList::RepeatType::kInteger, repetitions);
      return;
    }
    std::vector<GridTrackSize> track_sizes;
    for (const scoped_refptr<const CssValue>& item : repeat) {
      if (!CssGridLineNamesValue::Is(*item)) {
        track_sizes.push_back(ConvertGridTrackSize(state_, *item));
      }
    }
    list_.track_list.AddRepeater(std::move(track_sizes),
                                 GridTrackList::RepeatType::kInteger,
                                 repetitions);
  }

  StyleResolverState& state_;
  ComputedGridTrackList& list_;
  // The line that the next item is at.
  size_t line_ = 0;
};

// Gaps.

template <typename T>
T ConvertGapValue(StyleResolverState& state, const CssValue& value);

template <>
StyleColor ConvertGapValue(StyleResolverState& state, const CssValue& value) {
  return ConvertStyleColor(state, value);
}

template <>
EBorderStyle ConvertGapValue(StyleResolverState& state, const CssValue& value) {
  return ConvertKeyword<EBorderStyle>(value);
}

template <>
int ConvertGapValue(StyleResolverState& state, const CssValue& value) {
  return base::saturated_cast<uint16_t>(ConvertBorderWidth(state, value));
}

template <typename T>
GapDataList<T> ConvertGapDataList(StyleResolverState& state,
                                  const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return GapDataList<T>(ConvertGapValue<T>(state, value));
  }
  std::vector<typename GapDataList<T>::Item> items;
  for (const scoped_refptr<const CssValue>& item : *list) {
    const auto* const repeat = DynamicTo<CssRepeatValue>(item.get());
    if (!repeat) {
      items.emplace_back(ConvertGapValue<T>(state, *item));
      continue;
    }
    typename GapDataList<T>::Repeater repeater;
    for (const scoped_refptr<const CssValue>& repeated : repeat->Values()) {
      repeater.values.push_back(ConvertGapValue<T>(state, *repeated));
    }
    if (!repeat->IsAutoRepeat()) {
      repeater.count =
          ComputeInteger(*repeat->Repetitions(), state.LengthConversionData());
    }
    items.emplace_back(std::move(repeater));
  }
  return GapDataList<T>(std::move(items));
}

// Animations.

TimelineInset ConvertTimelineInset(StyleResolverState& state,
                                   const CssValue& value) {
  const auto& pair = To<CssValuePair>(value);
  return {.start = ConvertLengthOrAuto(state, pair.First()),
          .end = ConvertLengthOrAuto(state, pair.Second())};
}

// auto, none, a name, scroll() or view(), whose arguments are null where they
// are the default.
scoped_refptr<const CssValue> ConvertTimeline(StyleResolverState& state,
                                              const CssValue& value) {
  const auto* const view = DynamicTo<CssViewValue>(&value);
  if (!view || !view->Inset()) {
    return base::WrapRefCounted(&value);
  }
  const TimelineInset inset = ConvertTimelineInset(state, *view->Inset());
  return base::MakeRefCounted<CssViewValue>(
      base::WrapRefCounted(view->Axis()),
      base::MakeRefCounted<CssValuePair>(
          UnzoomedValue(state, inset.start), UnzoomedValue(state, inset.end),
          CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues));
}

// A range's end at `default_percent` of what it names, unless it says where.
scoped_refptr<const CssValue> ConvertRange(StyleResolverState& state,
                                           const CssValue& value,
                                           int default_percent) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    DCHECK(IsKeyword(value, CssValueId::kNormal) ||
           IsKeyword(value, CssValueId::kAuto));
    return base::WrapRefCounted(&value);
  }
  CssValueList::Values values;
  if (CssIdentifierValue::Is(list->First())) {
    values.push_back(base::WrapRefCounted(&list->First()));
  }
  if (!CssIdentifierValue::Is(list->Last())) {
    const Length offset = ConvertLength(state, list->Last());
    if (values.empty() || offset != Length::Percent(default_percent)) {
      values.push_back(UnzoomedValue(state, offset));
    }
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

// A length, a percentage or auto of a computed value at `zoom`, as the element
// reads it: Blink keeps a length zoomed and unzooms it by the element's zoom.
scoped_refptr<const CssValue> RezoomedLength(StyleResolverState& state,
                                             const CssValue& value,
                                             float zoom) {
  const auto* const length = DynamicTo<CssPrimitiveValue>(&value);
  if (!length || !(length->IsLength() || length->IsCalculated())) {
    return base::WrapRefCounted(&value);
  }
  return UnzoomedValue(
      state,
      ConvertToLength(*length,
                      state.LengthConversionData().CopyWithAdjustedZoom(zoom)));
}

// The same of an item of a timeline or a range.
scoped_refptr<const CssValue> RezoomedAnimationItem(StyleResolverState& state,
                                                    const CssValue& item,
                                                    float zoom) {
  if (const auto* const view = DynamicTo<CssViewValue>(&item)) {
    if (!view->Inset()) {
      return base::WrapRefCounted(&item);
    }
    const auto& inset = To<CssValuePair>(*view->Inset());
    return base::MakeRefCounted<CssViewValue>(
        base::WrapRefCounted(view->Axis()),
        base::MakeRefCounted<CssValuePair>(
            RezoomedLength(state, inset.First(), zoom),
            RezoomedLength(state, inset.Second(), zoom),
            CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues));
  }
  const auto* const range = DynamicTo<CssValueList>(&item);
  if (!range) {
    return base::WrapRefCounted(&item);
  }
  CssValueList::Values values;
  for (const scoped_refptr<const CssValue>& part : *range) {
    values.push_back(RezoomedLength(state, *part, zoom));
  }
  return base::MakeRefCounted<CssValueList>(range->separator(),
                                            std::move(values));
}

scoped_refptr<const CssValue> ConvertTimingFunction(StyleResolverState& state,
                                                    const CssValue& value) {
  using StepPosition = CssStepsTimingFunctionValue::StepPosition;
  const auto steps_value = [](int steps, StepPosition position) {
    return base::MakeRefCounted<CssStepsTimingFunctionValue>(
        CssNumericLiteralValue::Create(steps, CssUnit::kNumber), position);
  };
  if (IsKeyword(value, CssValueId::kStepStart)) {
    return steps_value(1, StepPosition::kStart);
  }
  if (IsKeyword(value, CssValueId::kStepEnd)) {
    return steps_value(1, StepPosition::kEnd);
  }
  if (const auto* const steps =
          DynamicTo<CssStepsTimingFunctionValue>(&value)) {
    const int least =
        steps->GetStepPosition() == StepPosition::kJumpNone ? 2 : 1;
    return steps_value(
        std::max(least, ComputeInteger(steps->NumberOfSteps(),
                                       state.LengthConversionData())),
        steps->GetStepPosition());
  }
  return base::WrapRefCounted(&value);
}

scoped_refptr<const CssValue> ConvertTime(StyleResolverState& state,
                                          const CssValue& value) {
  const auto* const time = DynamicTo<CssPrimitiveValue>(&value);
  return time ? CssNumericLiteralValue::Create(
                    ComputeSeconds(*time, state.LengthConversionData()),
                    CssUnit::kSeconds)
              : base::WrapRefCounted(&value);
}

scoped_refptr<const CssValue> ConvertAnimationItem(
    StyleResolverState& state,
    StyleAnimationData::Part part,
    const CssValue& value) {
  using Part = StyleAnimationData::Part;
  switch (part) {
    case Part::kDelayStart:
    case Part::kDuration:
    case Part::kTransitionDuration:
      return ConvertTime(state, value);
    case Part::kTimingFunction:
      return ConvertTimingFunction(state, value);
    case Part::kIterationCount: {
      const auto* const count = DynamicTo<CssPrimitiveValue>(&value);
      return count ? CssNumericLiteralValue::Create(
                         ComputeNumber(*count, state.LengthConversionData()),
                         CssUnit::kNumber)
                   : base::WrapRefCounted(&value);
    }
    case Part::kName: {
      const auto* const string = DynamicTo<CssStringValue>(&value);
      return string && string->Value().empty() ? Keyword(CssValueId::kNone)
                                               : base::WrapRefCounted(&value);
    }
    // The parser names the property all, where the initial value is the
    // keyword.
    case Part::kProperty:
      return IsKeyword(value, CssValueId::kAll)
                 ? base::MakeRefCounted<CssCustomIdentValue>(
                       CssPropertyId::kAll)
                 : base::WrapRefCounted(&value);
    case Part::kTimeline:
    case Part::kTimelineTriggerSource:
      return ConvertTimeline(state, value);
    case Part::kRangeStart:
    case Part::kTimelineTriggerActivationRangeStart:
    case Part::kTimelineTriggerActiveRangeStart:
      return ConvertRange(state, value, 0);
    case Part::kRangeEnd:
    case Part::kTimelineTriggerActivationRangeEnd:
    case Part::kTimelineTriggerActiveRangeEnd:
      return ConvertRange(state, value, 100);
    case Part::kBehavior:
    case Part::kComposition:
    case Part::kDirection:
    case Part::kFillMode:
    case Part::kPlayState:
    case Part::kTimelineTriggerName:
    case Part::kTriggerAttachments:
      return base::WrapRefCounted(&value);
  }
  NOTREACHED();
}

}  // namespace

StyleContentAlignmentData ConvertContentAlignmentData(StyleResolverState& state,
                                                      const CssValue& value) {
  const auto& content = To<CssContentDistributionValue>(value);
  return StyleContentAlignmentData(
      content.Position() == CssValueId::kInvalid
          ? ContentPosition::kNormal
          : FromKeyword<ContentPosition>(content.Position()),
      content.Distribution() == CssValueId::kInvalid
          ? ContentDistributionType::kDefault
          : FromKeyword<ContentDistributionType>(content.Distribution()),
      content.Overflow() == CssValueId::kInvalid
          ? OverflowAlignment::kDefault
          : FromKeyword<OverflowAlignment>(content.Overflow()));
}

StyleFlexWrapData ConvertFlexWrapData(StyleResolverState& state,
                                      const CssValue& value) {
  FlexWrapMode wrap_mode = FlexWrapMode::kNowrap;
  bool is_balanced = false;
  const auto add = [&](const CssValue& item) {
    if (IsKeyword(item, CssValueId::kBalance)) {
      is_balanced = true;
    } else {
      wrap_mode = ConvertKeyword<FlexWrapMode>(item);
    }
  };
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      add(*item);
    }
  } else {
    add(value);
  }
  if (is_balanced && wrap_mode == FlexWrapMode::kNowrap) {
    wrap_mode = FlexWrapMode::kWrap;
  }
  return StyleFlexWrapData(wrap_mode, is_balanced);
}

StyleSelfAlignmentData ConvertSelfOrDefaultAlignmentData(
    StyleResolverState& state,
    const CssValue& value) {
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  if (!pair) {
    return StyleSelfAlignmentData(ConvertKeyword<ItemPosition>(value),
                                  OverflowAlignment::kDefault);
  }
  switch (To<CssIdentifierValue>(pair->First()).value_id()) {
    case CssValueId::kLegacy:
      return StyleSelfAlignmentData(
          ConvertKeyword<ItemPosition>(pair->Second()),
          OverflowAlignment::kDefault, ItemPositionType::kLegacy);
    case CssValueId::kFirst:
      return StyleSelfAlignmentData(ItemPosition::kBaseline,
                                    OverflowAlignment::kDefault);
    case CssValueId::kLast:
      return StyleSelfAlignmentData(ItemPosition::kLastBaseline,
                                    OverflowAlignment::kDefault);
    default:
      return StyleSelfAlignmentData(
          ConvertKeyword<ItemPosition>(pair->Second()),
          ConvertKeyword<OverflowAlignment>(pair->First()));
  }
}

bool ConvertInternalAlignContentBlock(StyleResolverState& state,
                                      const CssValue& value) {
  return IsKeyword(value, CssValueId::kCenter);
}

GridAutoFlow ConvertGridAutoFlow(StyleResolverState& state,
                                 const CssValue& value) {
  bool is_column = false;
  bool is_dense = false;
  const auto add = [&](const CssValue& item) {
    is_column |= IsKeyword(item, CssValueId::kColumn);
    is_dense |= IsKeyword(item, CssValueId::kDense);
  };
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      add(*item);
    }
  } else {
    add(value);
  }
  if (is_column) {
    return is_dense ? kAutoFlowColumnDense : kAutoFlowColumn;
  }
  return is_dense ? kAutoFlowRowDense : kAutoFlowRow;
}

GridPosition ConvertGridPosition(StyleResolverState& state,
                                 const CssValue& value) {
  if (const auto* const name = DynamicTo<CssCustomIdentValue>(&value)) {
    return GridPosition(name->Value());
  }
  if (IsKeyword(value, CssValueId::kAuto)) {
    return GridPosition();
  }
  constexpr int kMaxLine = kGridMaxTracks;
  GridPosition::Type type = GridPosition::Type::kExplicit;
  // What a calculation that gives no valid number counts as.
  int position = 1;
  std::optional<std::u16string> name;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    if (IsKeyword(*item, CssValueId::kSpan)) {
      type = GridPosition::Type::kSpan;
    } else if (const auto* const line_name =
                   DynamicTo<CssCustomIdentValue>(item.get())) {
      name = line_name->Value();
    } else {
      const int number = ComputeInteger(To<CssPrimitiveValue>(*item),
                                        state.LengthConversionData());
      if (type == GridPosition::Type::kSpan) {
        position = std::clamp(number, 1, kMaxLine);
      } else if (number != 0) {
        position = std::clamp(number, -kMaxLine, kMaxLine);
      }
    }
  }
  return GridPosition(type, position, std::move(name));
}

scoped_refptr<const ComputedGridTemplateAreas> ConvertGridTemplateAreas(
    StyleResolverState& state,
    const CssValue& value) {
  if (IsKeyword(value, CssValueId::kNone)) {
    return nullptr;
  }
  const auto& areas = To<CssGridTemplateAreasValue>(value);
  return base::MakeRefCounted<ComputedGridTemplateAreas>(
      areas.Areas(), areas.RowCount(), areas.ColumnCount());
}

scoped_refptr<const ComputedGridTrackList> ConvertGridTrackList(
    StyleResolverState& state,
    const CssValue& value) {
  if (IsKeyword(value, CssValueId::kNone)) {
    return nullptr;
  }
  auto list = base::MakeRefCounted<ComputedGridTrackList>();
  GridTrackListConverter converter(state, *list);
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    if (IsKeyword(*item, CssValueId::kSubgrid)) {
      list->is_subgrid = true;
    } else {
      converter.Add(*item);
    }
  }
  return list;
}

GridTrackList ConvertGridTrackSizeList(StyleResolverState& state,
                                       const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return GridTrackList(ConvertGridTrackSize(state, value));
  }
  std::vector<GridTrackSize> track_sizes;
  for (const scoped_refptr<const CssValue>& item : *list) {
    track_sizes.push_back(ConvertGridTrackSize(state, *item));
  }
  GridTrackList track_list;
  track_list.AddRepeater(std::move(track_sizes));
  return track_list;
}

std::optional<Length> ConvertGapLength(StyleResolverState& state,
                                       const CssValue& value) {
  if (IsKeyword(value, CssValueId::kNormal)) {
    return std::nullopt;
  }
  return ConvertLength(state, value);
}

Length ConvertGapDecorationInsetLength(StyleResolverState& state,
                                       const CssValue& value) {
  return IsKeyword(value, CssValueId::kOverlapJoin)
             ? Length(Length::kOverlapJoin)
             : ConvertLength(state, value);
}

GapDataList<StyleColor> ConvertGapDecorationColorDataList(
    StyleResolverState& state,
    const CssValue& value) {
  // A link has no more than one, so that none tells whether it was visited.
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (list && (list->size() != 1 || CssRepeatValue::Is(**list->begin())) &&
      state.builder().InsideLink() != EInsideLink::kNotInsideLink) {
    return GapDataList<StyleColor>(StyleColor());
  }
  return ConvertGapDataList<StyleColor>(state, value);
}

GapDataList<EBorderStyle> ConvertGapDecorationStyleDataList(
    StyleResolverState& state,
    const CssValue& value) {
  return ConvertGapDataList<EBorderStyle>(state, value);
}

GapDataList<int> ConvertGapDecorationWidthDataList(StyleResolverState& state,
                                                   const CssValue& value) {
  return ConvertGapDataList<int>(state, value);
}

scoped_refptr<const StyleNameList> ConvertAnchorName(StyleResolverState& state,
                                                     const CssValue& value) {
  return ConvertNames(state, value);
}

StyleNameScope ConvertAnchorScope(StyleResolverState& state,
                                  const CssValue& value) {
  return ConvertNameScope(state, value);
}

StyleKeywordOrName ConvertPositionAnchor(StyleResolverState& state,
                                         const CssValue& value) {
  return ConvertKeywordOrName(state, value);
}

PositionArea ConvertPositionArea(const CssValue& value,
                                 bool allow_any_keyword) {
  const auto span = [](const CssValue& keyword) {
    return PositionArea::Span::FromKeyword(
        To<CssIdentifierValue>(keyword).value_id());
  };
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    return PositionArea(span(pair->First()), span(pair->Second()));
  }
  const CssValueId keyword = To<CssIdentifierValue>(value).value_id();
  if (keyword == CssValueId::kNone) {
    return PositionArea();
  }
  if (css_parsing_utils::IsRepeatedPositionAreaValue(keyword)) {
    return PositionArea(span(value), span(value));
  }
  return PositionArea(
      span(value), PositionArea::Span::FromKeyword(allow_any_keyword
                                                       ? CssValueId::kAny
                                                       : CssValueId::kSpanAll));
}

PositionTryFallback ConvertPositionTryFallback(const CssValue& value,
                                               StyleTreeId tree,
                                               bool allow_any_keyword) {
  PositionTryFallback fallback;
  if (CssValuePair::Is(value) || CssIdentifierValue::Is(value)) {
    fallback.position_area = ConvertPositionArea(value, allow_any_keyword);
    return fallback;
  }
  auto tactic = fallback.tactics.begin();
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    if (const auto* const name = DynamicTo<CssCustomIdentValue>(item.get())) {
      fallback.rule_name = ScopedCssName{.name = name->Value(), .tree = tree};
    } else {
      CHECK(tactic != fallback.tactics.end());
      *tactic++ = ConvertKeyword<TryTactic>(*item);
    }
  }
  return fallback;
}

scoped_refptr<const PositionTryFallbacks> ConvertPositionTryFallbacks(
    StyleResolverState& state,
    const CssValue& value) {
  if (IsKeyword(value, CssValueId::kNone)) {
    return nullptr;
  }
  std::vector<PositionTryFallback> fallbacks;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    fallbacks.push_back(ConvertPositionTryFallback(*item, state.ValueTreeId()));
  }
  return base::MakeRefCounted<PositionTryFallbacks>(std::move(fallbacks));
}

PositionVisibility ConvertPositionVisibility(StyleResolverState& state,
                                             const CssValue& value) {
  return ConvertFlags<PositionVisibility, CssValueId::kAlways>(state, value);
}

std::vector<std::u16string> ConvertContainerName(StyleResolverState& state,
                                                 const CssValue& value) {
  const scoped_refptr<const StyleNameList> names = ConvertNames(state, value);
  return names ? names->Names() : std::vector<std::u16string>();
}

std::optional<std::u16string> ConvertPage(StyleResolverState& state,
                                          const CssValue& value) {
  const auto* const name = DynamicTo<CssCustomIdentValue>(&value);
  return name ? std::optional(name->Value()) : std::nullopt;
}

ScrollbarGutter ConvertScrollbarGutter(StyleResolverState& state,
                                       const CssValue& value) {
  return ConvertFlags<ScrollbarGutter, CssValueId::kAuto>(state, value);
}

scoped_refptr<const CssValue> ConvertScrollMarkerGroup(
    StyleResolverState& state,
    const CssValue& value) {
  if (IsKeyword(value, CssValueId::kNone)) {
    return nullptr;
  }
  // ScrollMarkerGroup::CSSValueFromComputedStyleInternal() gives the position
  // alone where the modes are off.
  if (CssValuePair::Is(value) ||
      !state.features().IsEnabled(
          bindings::RuntimeFeature::kCSSScrollMarkerGroupModes)) {
    return base::WrapRefCounted(&value);
  }
  return base::MakeRefCounted<CssValuePair>(
      base::WrapRefCounted(&value), Keyword(CssValueId::kLinks),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

ScrollSnapAlign ConvertSnapAlign(StyleResolverState& state,
                                 const CssValue& value) {
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    return {.block = ConvertKeyword<SnapAlignment>(pair->First()),
            .inline_ = ConvertKeyword<SnapAlignment>(pair->Second())};
  }
  const auto alignment = ConvertKeyword<SnapAlignment>(value);
  return {.block = alignment, .inline_ = alignment};
}

ScrollSnapType ConvertSnapType(StyleResolverState& state,
                               const CssValue& value) {
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    return {.is_none = false,
            .axis = ConvertKeyword<SnapAxis>(pair->First()),
            .strictness = ConvertKeyword<SnapStrictness>(pair->Second())};
  }
  if (IsKeyword(value, CssValueId::kNone)) {
    return ScrollSnapType();
  }
  return {.is_none = false, .axis = ConvertKeyword<SnapAxis>(value)};
}

scoped_refptr<const StyleNameList> ConvertScrollTimelineName(
    StyleResolverState& state,
    const CssValue& value) {
  return ConvertNames(state, value);
}

StyleNameScope ConvertTimelineScope(StyleResolverState& state,
                                    const CssValue& value) {
  return ConvertNameScope(state, value);
}

StyleNameScope ConvertTriggerScope(StyleResolverState& state,
                                   const CssValue& value) {
  return ConvertNameScope(state, value);
}

std::vector<TimelineAxis> ConvertViewTimelineAxis(StyleResolverState& state,
                                                  const CssValue& value) {
  std::vector<TimelineAxis> axes;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    axes.push_back(ConvertKeyword<TimelineAxis>(*item));
  }
  return axes;
}

std::vector<TimelineInset> ConvertViewTimelineInset(StyleResolverState& state,
                                                    const CssValue& value) {
  std::vector<TimelineInset> insets;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    insets.push_back(ConvertTimelineInset(state, *item));
  }
  return insets;
}

scoped_refptr<const StyleNameList> ConvertViewTimelineName(
    StyleResolverState& state,
    const CssValue& value) {
  return ConvertNames(state, value);
}

scoped_refptr<const CssValue> ConvertAnimationPart(
    StyleResolverState& state,
    StyleAnimationData::Part part,
    const CssValue& value) {
  CssValueList::Values values;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    values.push_back(ConvertAnimationItem(state, part, *item));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

scoped_refptr<const StyleAnimationData> InheritedAnimationData(
    StyleResolverState& state,
    const StyleAnimationData* data,
    StyleAnimationData::Part part,
    const StyleAnimationData* parent_data) {
  using Part = StyleAnimationData::Part;
  scoped_refptr<const StyleAnimationData> inherited =
      StyleAnimationData::WithInherited(data, part, parent_data);
  const CssValue* const value = StyleAnimationData::ValueOf(parent_data, part);
  const float parent_zoom = state.parent_style().EffectiveZoom();
  if (!value || parent_zoom == state.builder().EffectiveZoom()) {
    return inherited;
  }
  switch (part) {
    case Part::kRangeEnd:
    case Part::kRangeStart:
    case Part::kTimeline:
    case Part::kTimelineTriggerActivationRangeEnd:
    case Part::kTimelineTriggerActivationRangeStart:
    case Part::kTimelineTriggerActiveRangeEnd:
    case Part::kTimelineTriggerActiveRangeStart:
    case Part::kTimelineTriggerSource:
      break;
    default:
      return inherited;
  }
  CssValueList::Values values;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(*value)) {
    values.push_back(RezoomedAnimationItem(state, *item, parent_zoom));
  }
  return StyleAnimationData::With(
      inherited.get(), part,
      base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                         std::move(values)));
}

std::optional<double> ConvertInterestDelayValue(StyleResolverState& state,
                                                const CssValue& value) {
  if (IsKeyword(value, CssValueId::kNormal)) {
    return std::nullopt;
  }
  return ComputeSeconds(To<CssPrimitiveValue>(value),
                        state.LengthConversionData());
}

scoped_refptr<const StyleNameList> ConvertViewTransitionClass(
    StyleResolverState& state,
    const CssValue& value) {
  return ConvertNames(state, value);
}

StyleKeywordOrName ConvertViewTransitionGroup(StyleResolverState& state,
                                              const CssValue& value) {
  return ConvertKeywordOrName(state, value);
}

scoped_refptr<const StyleViewTransitionName> ConvertViewTransitionName(
    StyleResolverState& state,
    const CssValue& value) {
  if (const auto* const name = DynamicTo<CssCustomIdentValue>(&value)) {
    return base::MakeRefCounted<StyleViewTransitionName>(
        ScopedCssName{.name = name->Value(), .tree = state.ValueTreeId()});
  }
  return IsKeyword(value, CssValueId::kNone)
             ? nullptr
             : base::MakeRefCounted<StyleViewTransitionName>();
}

}  // namespace mitto::style_builder_converter
