// Copyright 2023 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/cssom_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include "mitto/style/computed_value_layout.h"

#include <stddef.h>

#include <algorithm>
#include <concepts>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/stack_allocated.h"
#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/computed_style_keywords.h"
#include "mitto/css/css_anchor_parsing.h"
#include "mitto/css/css_content_distribution_value.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_grid_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_repeat_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/length.h"
#include "mitto/style/style_will_change_data.h"

namespace mitto {

namespace {

using computed_value_conversion::AutoValue;
using computed_value_conversion::CommaSeparated;
using computed_value_conversion::KeywordValue;
using computed_value_conversion::NumberValue;
using computed_value_conversion::PixelValue;
using computed_value_conversion::SpaceSeparated;
using computed_value_conversion::ValueOf;

using Part = StyleAnimationData::Part;
using Values = CssValueList::Values;

bool IsKeyword(const CssValue& value, CssValueId keyword) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == keyword;
}

scoped_refptr<const CssValue> NoneValue() {
  return KeywordValue(CssValueId::kNone);
}

scoped_refptr<const CssValue> NameValue(std::u16string name) {
  return base::MakeRefCounted<CssCustomIdentValue>(std::move(name));
}

scoped_refptr<const CssValue> SlashSeparated(Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSlash,
                                            std::move(values));
}

// The two, or the first alone if they are the same.
scoped_refptr<const CssValue> DistinctPair(
    scoped_refptr<const CssValue> first,
    scoped_refptr<const CssValue> second) {
  return base::MakeRefCounted<CssValuePair>(
      std::move(first), std::move(second),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

// Where a list of names says none of one, its name is empty.
Values NameValues(const std::vector<std::u16string>& names) {
  Values values;
  for (const std::u16string& name : names) {
    values.push_back(name.empty() ? NoneValue() : NameValue(name));
  }
  return values;
}

// Grids.

scoped_refptr<const CssValue> ValueOfTrackSize(const GridTrackSize& size,
                                               const ComputedStyle& style) {
  switch (size.GetType()) {
    case GridTrackSize::Type::kLength:
      return ValueOf(size.MinTrackBreadth(), style);
    case GridTrackSize::Type::kMinMax:
      if (size.MinTrackBreadth().IsAuto() && size.MaxTrackBreadth().IsFlex()) {
        return ValueOf(size.MaxTrackBreadth(), style);
      }
      return base::MakeRefCounted<CssFunctionValue>(
          CssValueId::kMinmax, CssValueList::Separator::kComma,
          Values{ValueOf(size.MinTrackBreadth(), style),
                 ValueOf(size.MaxTrackBreadth(), style)});
    case GridTrackSize::Type::kFitContent:
      return base::MakeRefCounted<CssFunctionValue>(
          CssValueId::kFitContent, CssValueList::Separator::kComma,
          Values{ValueOf(size.FitContentTrackBreadth(), style)});
  }
  NOTREACHED();
}

// Writes the tracks of a grid as its value has them, with the names of their
// lines.
class GridTrackListWriter {
  STACK_ALLOCATED();

 public:
  // For a grid that has a box, Chrome writes all names of a line both in a
  // repeat() and beside it.
  GridTrackListWriter(const ComputedGridTrackList& list,
                      bool has_box,
                      const ComputedStyle& style)
      : list_(list), has_box_(has_box), style_(style) {}
  GridTrackListWriter(const GridTrackListWriter&) = delete;
  GridTrackListWriter& operator=(const GridTrackListWriter&) = delete;

  scoped_refptr<const CssValue> Write() {
    Values values;
    if (list_.is_subgrid) {
      values.push_back(KeywordValue(CssValueId::kSubgrid));
    }
    for (const GridTrackList::Repeater& repeater :
         list_.track_list.Repeaters()) {
      using RepeatType = GridTrackList::RepeatType;
      if (repeater.type == RepeatType::kNoRepeat) {
        AddNames(line_, Names::kOutsideRepeat, values);
        AddTrackSize(repeater, 0, values);
        ++line_;
        continue;
      }
      if (!list_.is_subgrid) {
        AddNames(line_, Names::kOutsideRepeat, values);
      }
      if (repeater.type == RepeatType::kInteger) {
        values.push_back(IntegerRepeat(repeater));
        line_ += repeater.size * repeater.count;
      } else {
        values.push_back(AutoRepeat(repeater));
        ++line_;
      }
    }
    if (!list_.is_subgrid) {
      AddNames(line_, Names::kOutsideRepeat, values);
    }
    return SpaceSeparated(std::move(values));
  }

 private:
  // Which names of a line to write. A line between a repeat() with a number and
  // what is next to it has names of both.
  enum class Names { kOutsideRepeat, kInIntegerRepeat, kInAutoRepeat };

  // A subgrid writes the brackets of a line without names too.
  void AddNames(size_t line, Names names, Values& values) const {
    if (has_box_ && list_.is_subgrid && line == 0 &&
        !list_.auto_repeat_ordered_named_lines.empty()) {
      // Chrome takes the automatic repeat for one that the subgrid had no room
      // for, and skips its line.
      return;
    }
    const OrderedNamedGridLines& lines =
        names == Names::kInAutoRepeat ? list_.auto_repeat_ordered_named_lines
                                      : list_.ordered_named_lines;
    Values name_values;
    if (const auto found = lines.find(line); found != lines.end()) {
      for (const NamedGridLine& name : found->second) {
        if (has_box_ ||
            (names == Names::kInIntegerRepeat ? name.is_first_repeat
                                              : !name.is_in_repeat)) {
          name_values.push_back(NameValue(name.name));
        }
      }
    }
    if (!name_values.empty() || list_.is_subgrid) {
      values.push_back(
          base::MakeRefCounted<CssGridLineNamesValue>(std::move(name_values)));
    }
  }

  void AddTrackSize(const GridTrackList::Repeater& repeater,
                    size_t index,
                    Values& values) const {
    if (!list_.is_subgrid) {
      values.push_back(ValueOfTrackSize(repeater.track_sizes[index], style_));
    }
  }

  scoped_refptr<const CssValue> IntegerRepeat(
      const GridTrackList::Repeater& repeater) const {
    Values values;
    for (size_t i = 0; i < repeater.size; ++i) {
      AddNames(line_ + i, Names::kInIntegerRepeat, values);
      AddTrackSize(repeater, i, values);
    }
    if (!list_.is_subgrid) {
      AddNames(line_ + repeater.size, Names::kInIntegerRepeat, values);
    }
    return base::MakeRefCounted<CssGridIntegerRepeatValue>(
        NumberValue(repeater.count), kGridMaxTracks, std::move(values));
  }

  scoped_refptr<const CssValue> AutoRepeat(
      const GridTrackList::Repeater& repeater) const {
    Values values;
    for (size_t i = 0; i < repeater.size; ++i) {
      AddNames(i, Names::kInAutoRepeat, values);
      AddTrackSize(repeater, i, values);
    }
    for (size_t i = repeater.size;
         i < list_.auto_repeat_ordered_named_lines.size(); ++i) {
      AddNames(i, Names::kInAutoRepeat, values);
    }
    return base::MakeRefCounted<CssGridAutoRepeatValue>(
        repeater.type == GridTrackList::RepeatType::kAutoFill
            ? CssValueId::kAutoFill
            : CssValueId::kAutoFit,
        std::move(values));
  }

  const ComputedGridTrackList& list_;
  const bool has_box_;
  const ComputedStyle& style_;
  // As if a repeat(auto-fill, ...) were a single track.
  size_t line_ = 0;
};

// Writes the tracks that layout gave a grid, with the names of their lines.
class UsedGridTrackListWriter {
  STACK_ALLOCATED();

 public:
  UsedGridTrackListWriter(const ComputedGridTrackList& list,
                          const UsedGridTracks& tracks,
                          const ComputedStyle& style)
      : list_(list),
        tracks_(tracks),
        style_(style),
        auto_repeat_size_(list.track_list.AutoRepeatTrackCount()) {}
  UsedGridTrackListWriter(const UsedGridTrackListWriter&) = delete;
  UsedGridTrackListWriter& operator=(const UsedGridTrackListWriter&) = delete;

  scoped_refptr<const CssValue> Write() const {
    Values values;
    if (list_.is_subgrid) {
      values.push_back(KeywordValue(CssValueId::kSubgrid));
      AddLinesOfSubgrid(values);
      return SpaceSeparated(std::move(values));
    }
    // The lines have their numbers from the start of the explicit grid, before
    // which implicit tracks may lie.
    const size_t start = tracks_.explicit_start;
    for (size_t i = 0; i < tracks_.sizes.size(); ++i) {
      if (i >= start) {
        AddNames(i - start, values);
      }
      values.push_back(PixelValue(tracks_.sizes[i].ToFloat(), style_));
    }
    if (tracks_.sizes.size() >= start) {
      AddNames(tracks_.sizes.size() - start, values);
    }
    return SpaceSeparated(std::move(values));
  }

 private:
  void AddLinesOfSubgrid(Values& values) const {
    const size_t start = tracks_.explicit_start;
    size_t end = tracks_.explicit_end - tracks_.explicit_start + 1;
    // An automatic repeat that the subgrid had no room for still counts as a
    // line, which is not written.
    const bool has_collapsed_repeat =
        !list_.auto_repeat_ordered_named_lines.empty() &&
        !tracks_.auto_repeat_track_count;
    if (has_collapsed_repeat && list_.auto_repeat_insertion_point < end) {
      ++end;
    }
    for (size_t i = start; i < end; ++i) {
      const size_t line = i - start;
      if (!has_collapsed_repeat || line != list_.auto_repeat_insertion_point) {
        AddNames(line, values);
      }
    }
  }

  // A subgrid writes the brackets of a line without names too.
  void AddNames(size_t line, Values& values) const {
    Values names;
    AppendNamesOfLine(line, names);
    if (!names.empty() || list_.is_subgrid) {
      values.push_back(
          base::MakeRefCounted<CssGridLineNamesValue>(std::move(names)));
    }
  }

  void AppendNamesOfLine(size_t line, Values& names) const {
    const size_t repeat_start = list_.auto_repeat_insertion_point;
    const size_t repeat_count = tracks_.auto_repeat_track_count;
    if (!repeat_count || line < repeat_start) {
      AppendNames(list_.ordered_named_lines, line, names);
      return;
    }
    const size_t repeat_end = repeat_start + repeat_count;
    if (line > repeat_end) {
      // The list counts the automatic repeat as a single track.
      AppendNames(list_.ordered_named_lines, line - (repeat_count - 1), names);
      return;
    }
    const OrderedNamedGridLines& repeat_lines =
        list_.auto_repeat_ordered_named_lines;
    if (line == repeat_start) {
      AppendNames(list_.ordered_named_lines, line, names);
      AppendNames(repeat_lines, 0, names);
      return;
    }
    if (line == repeat_end) {
      AppendNames(repeat_lines, auto_repeat_size_, names);
      AppendNames(list_.ordered_named_lines, repeat_start + 1, names);
      return;
    }
    // Where one repetition ends, the next one starts.
    const size_t line_in_repetition = (line - repeat_start) % auto_repeat_size_;
    if (!line_in_repetition) {
      AppendNames(repeat_lines, auto_repeat_size_, names);
    }
    AppendNames(repeat_lines, line_in_repetition, names);
  }

  static void AppendNames(const OrderedNamedGridLines& lines,
                          size_t line,
                          Values& names) {
    if (const auto found = lines.find(line); found != lines.end()) {
      for (const NamedGridLine& name : found->second) {
        names.push_back(NameValue(name.name));
      }
    }
  }

  const ComputedGridTrackList& list_;
  const UsedGridTracks& tracks_;
  const ComputedStyle& style_;
  // How many tracks an automatic repeat has, each time.
  const size_t auto_repeat_size_;
};

// Whether a grid that has a box has no tracks to write.
bool HasNoUsedGridTracks(const ComputedGridTrackList& list,
                         const UsedGridTracks& tracks) {
  if (list.is_subgrid) {
    // `subgrid` means `none` where there is no parent grid to go by.
    return !tracks.is_subgrid;
  }
  return (list.track_list.Repeaters().empty() && tracks.sizes.empty()) ||
         list.track_list.HasIntrinsicSizedRepeater();
}

bool HasGridRepeat(const CssValue& tracks) {
  const auto* const list = DynamicTo<CssValueList>(&tracks);
  return list && std::ranges::any_of(*list, [](const auto& track) {
           return CssGridAutoRepeatValue::Is(*track) ||
                  CssGridIntegerRepeatValue::Is(*track);
         });
}

// Whether a shorthand has to write the end of an item, which would otherwise be
// what the start implies.
bool NeedsGridLineEnd(const CssValue& start, const CssValue& end) {
  return CssValueList::Is(end) ||
         (!(end == start) && (CssCustomIdentValue::Is(start) ||
                              !IsKeyword(end, CssValueId::kAuto)));
}

// Gaps.

template <typename T>
scoped_refptr<const CssValue> ValueOfGapDataList(const GapDataList<T>& list,
                                                 const ComputedStyle& style) {
  const auto value_of = [&style](const T& item) {
    if constexpr (std::same_as<T, int>) {
      return computed_value_conversion::PixelValue(item, style);
    } else {
      return ValueOf(item, style);
    }
  };
  Values values;
  for (const typename GapDataList<T>::Item& item : list.Items()) {
    if (const T* const value = std::get_if<T>(&item)) {
      values.push_back(value_of(*value));
      continue;
    }
    const auto& repeater = std::get<typename GapDataList<T>::Repeater>(item);
    Values repeated;
    for (const T& value : repeater.values) {
      repeated.push_back(value_of(value));
    }
    values.push_back(base::MakeRefCounted<CssRepeatValue>(
        repeater.count ? NumberValue(*repeater.count) : nullptr,
        base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                           std::move(repeated))));
  }
  return CommaSeparated(std::move(values));
}

// The rule with one width, style and color, without those that no rule has to
// say.
scoped_refptr<const CssValue> GapRuleValue(const CssValue& width,
                                           const CssValue& line_style,
                                           const CssValue& color) {
  Values values;
  values.push_back(base::WrapRefCounted(&width));
  if (!IsKeyword(line_style, CssValueId::kNone)) {
    values.push_back(base::WrapRefCounted(&line_style));
  }
  if (!IsKeyword(color, CssValueId::kCurrentcolor)) {
    values.push_back(base::WrapRefCounted(&color));
  }
  return SpaceSeparated(std::move(values));
}

// Anchors.

// A keyword that stands for either axis, and those that stand for one.
struct AxisKeywords {
  CssValueId either;
  CssValueId block;
  CssValueId inline_;
};

constexpr AxisKeywords kAxisKeywords[] = {
    {CssValueId::kStart, CssValueId::kBlockStart, CssValueId::kInlineStart},
    {CssValueId::kEnd, CssValueId::kBlockEnd, CssValueId::kInlineEnd},
    {CssValueId::kSpanStart, CssValueId::kSpanBlockStart,
     CssValueId::kSpanInlineStart},
    {CssValueId::kSpanEnd, CssValueId::kSpanBlockEnd,
     CssValueId::kSpanInlineEnd},
    {CssValueId::kSelfStart, CssValueId::kSelfBlockStart,
     CssValueId::kSelfInlineStart},
    {CssValueId::kSelfEnd, CssValueId::kSelfBlockEnd,
     CssValueId::kSelfInlineEnd},
    {CssValueId::kSpanSelfStart, CssValueId::kSpanSelfBlockStart,
     CssValueId::kSpanSelfInlineStart},
    {CssValueId::kSpanSelfEnd, CssValueId::kSpanSelfBlockEnd,
     CssValueId::kSpanSelfInlineEnd},
};

CssValueId KeywordOfOneAxis(CssValueId keyword,
                            CssValueId AxisKeywords::* axis) {
  for (const AxisKeywords& keywords : kAxisKeywords) {
    if (keywords.either == keyword) {
      return keywords.*axis;
    }
  }
  return keyword;
}

CssValueId KeywordOfEitherAxis(CssValueId keyword) {
  for (const AxisKeywords& keywords : kAxisKeywords) {
    if (keywords.block == keyword || keywords.inline_ == keyword) {
      return keywords.either;
    }
  }
  return keyword;
}

// Scrolling and animations.

scoped_refptr<const CssValue> ValueOfTimelineInset(const TimelineInset& inset,
                                                   const ComputedStyle& style) {
  return DistinctPair(ValueOf(inset.start, style), ValueOf(inset.end, style));
}

// Of scroll-timeline, or with `insets` of view-timeline. An empty list says
// that the lists do not go together.
scoped_refptr<const CssValue> TimelineShorthandValue(
    const StyleNameList* names,
    const std::vector<TimelineAxis>& axes,
    const std::vector<TimelineInset>* insets,
    const ComputedStyle& style) {
  const TimelineInset initial_inset;
  const size_t count = names ? names->Names().size() : 1;
  const bool has_axes =
      !axes.empty() && !(axes.size() == 1 && axes[0] == TimelineAxis::kBlock);
  const bool has_insets =
      insets && !insets->empty() &&
      !(insets->size() == 1 && (*insets)[0] == initial_inset);
  Values values;
  if ((has_axes && axes.size() != count) ||
      (has_insets && insets->size() != count)) {
    return CommaSeparated(std::move(values));
  }
  for (size_t i = 0; i < count; ++i) {
    Values timeline;
    timeline.push_back(names && !names->Names()[i].empty()
                           ? NameValue(names->Names()[i])
                           : NoneValue());
    if (has_axes && axes[i] != TimelineAxis::kBlock) {
      timeline.push_back(ValueOf(axes[i], style));
    }
    if (has_insets && !((*insets)[i] == initial_inset)) {
      timeline.push_back(ValueOfTimelineInset((*insets)[i], style));
    }
    values.push_back(SpaceSeparated(std::move(timeline)));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> InitialAnimationPart(Part part) {
  switch (part) {
    case Part::kDelayStart:
    case Part::kTransitionDuration:
      return CssNumericLiteralValue::Create(0, CssUnit::kSeconds);
    case Part::kDuration:
    case Part::kTimeline:
    case Part::kTimelineTriggerActiveRangeEnd:
    case Part::kTimelineTriggerActiveRangeStart:
    case Part::kTimelineTriggerSource:
      return AutoValue();
    case Part::kTimingFunction:
      return KeywordValue(CssValueId::kEase);
    case Part::kComposition:
      return KeywordValue(CssValueId::kReplace);
    case Part::kBehavior:
    case Part::kDirection:
    case Part::kRangeEnd:
    case Part::kRangeStart:
    case Part::kTimelineTriggerActivationRangeEnd:
    case Part::kTimelineTriggerActivationRangeStart:
      return KeywordValue(CssValueId::kNormal);
    case Part::kFillMode:
    case Part::kName:
    case Part::kTimelineTriggerName:
    case Part::kTriggerAttachments:
      return NoneValue();
    case Part::kIterationCount:
      return NumberValue(1);
    case Part::kPlayState:
      return KeywordValue(CssValueId::kRunning);
    case Part::kProperty:
      return base::MakeRefCounted<CssCustomIdentValue>(CssPropertyId::kAll);
  }
  NOTREACHED();
}

// ComputedStyleUtils::CreateTransitionPropertyValue(): an item of
// transition-property that names a property holds the name as text, that of an
// alias for an alias, where the parser's holds the property.
scoped_refptr<const CssValue> TransitionPropertyItem(const CssValue& item) {
  const auto* const ident = DynamicTo<CssCustomIdentValue>(&item);
  if (!ident || !ident->IsKnownPropertyId()) {
    return base::WrapRefCounted(&item);
  }
  return base::MakeRefCounted<CssCustomIdentValue>(
      base::ASCIIToUTF16(CssProperty::Get(ident->ValueAsPropertyId()).name));
}

// The lists of an element's animations, where a shorter one repeats.
class AnimationParts {
  STACK_ALLOCATED();

 public:
  explicit AnimationParts(const StyleAnimationData* data) : data_(data) {}

  size_t Count(Part part) const {
    const CssValue* const list = StyleAnimationData::ValueOf(data_, part);
    return list ? To<CssValueList>(*list).size() : 1;
  }
  scoped_refptr<const CssValue> Item(Part part, size_t index) const {
    const CssValue* const value = StyleAnimationData::ValueOf(data_, part);
    if (!value) {
      return InitialAnimationPart(part);
    }
    const auto& list = To<CssValueList>(*value);
    return base::WrapRefCounted(&list.Item(index % list.size()));
  }
  bool IsInitial(Part part, size_t index) const {
    return *Item(part, index) == *InitialAnimationPart(part);
  }
  bool HasSingleInitial(Part part) const {
    return Count(part) == 1 && IsInitial(part, 0);
  }

 private:
  const StyleAnimationData* const data_;
};

// The part of an animation that its name could be taken for, as both are a
// keyword.
std::optional<Part> PartThatNameLooksLike(const CssValue& name) {
  const auto* const ident = DynamicTo<CssCustomIdentValue>(&name);
  if (!ident && !CssStringValue::Is(name)) {
    return std::nullopt;
  }
  struct Words {
    Part part;
    std::initializer_list<std::string_view> words;
  };
  static constexpr Words kWords[] = {
      {Part::kTimingFunction,
       {"linear", "ease", "ease-in", "ease-out", "ease-in-out", "step-start",
        "step-end"}},
      {Part::kFillMode, {"none", "forwards", "backwards", "both"}},
      {Part::kDirection,
       {"normal", "reverse", "alternate", "alternate-reverse"}},
      {Part::kPlayState, {"running", "paused"}},
  };
  const std::u16string& text =
      ident ? ident->Value() : To<CssStringValue>(name).Value();
  for (const Words& words : kWords) {
    if (std::ranges::any_of(words.words, [&text](std::string_view word) {
          return base::EqualsCaseInsensitiveASCII(text, word);
        })) {
      return words.part;
    }
  }
  return std::nullopt;
}

// What a range's start names, such as `entry`, or null.
const CssValue* NameOfRange(const CssValue& range) {
  const auto* const list = DynamicTo<CssValueList>(&range);
  return list && CssIdentifierValue::Is(list->First()) ? &list->First()
                                                       : nullptr;
}

// Whether the end of a range is 100% of what its start names, which goes
// without saying.
bool IsImpliedRangeEnd(const CssValue& start, const CssValue& end) {
  const CssValue* const name = NameOfRange(start);
  const auto* const list = DynamicTo<CssValueList>(&end);
  if (!list) {
    DCHECK(IsKeyword(end, CssValueId::kNormal));
    return !name;
  }
  return list->size() == 1 &&
         list->First() == (name ? *name
                                : *CssNumericLiteralValue::Create(
                                      100, CssUnit::kPercentage));
}

// `start` and `end` in a row. Those of a trigger's active range may be auto.
scoped_refptr<const CssValueList> RangeValue(
    scoped_refptr<const CssValue> start,
    scoped_refptr<const CssValue> end,
    bool is_active_range) {
  bool has_end = !IsKeyword(*end, CssValueId::kAuto);
  if (has_end && !(is_active_range && IsKeyword(*end, CssValueId::kNormal))) {
    if (IsKeyword(*start, CssValueId::kAuto)) {
      start = KeywordValue(CssValueId::kNormal);
    }
    has_end = !IsImpliedRangeEnd(*start, *end);
  }
  Values values = {std::move(start)};
  if (has_end) {
    values.push_back(std::move(end));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

}  // namespace

namespace computed_value_conversion {

scoped_refptr<const CssValue> ValueOf(const StyleContentAlignmentData& data,
                                      const ComputedStyle& style) {
  const ContentPosition position = data.GetComputedPosition();
  const bool is_distributed =
      data.Distribution() != ContentDistributionType::kDefault;
  CssValueId position_keyword = CssValueId::kInvalid;
  CssValueId overflow = CssValueId::kInvalid;
  if (position != ContentPosition::kNormal) {
    position_keyword = ToKeyword(position);
    if (position != ContentPosition::kLastBaseline &&
        (position >= ContentPosition::kCenter || is_distributed) &&
        data.Overflow() != OverflowAlignment::kDefault) {
      overflow = ToKeyword(data.Overflow());
    }
  } else if (!is_distributed) {
    position_keyword = CssValueId::kNormal;
  }
  return base::MakeRefCounted<CssContentDistributionValue>(
      is_distributed ? ToKeyword(data.Distribution()) : CssValueId::kInvalid,
      position_keyword, overflow);
}

scoped_refptr<const CssValue> ValueOf(const StyleFlexWrapData& data,
                                      const ComputedStyle& style) {
  if (!data.IsBalanced()) {
    return ValueOf(data.GetWrapMode(), style);
  }
  Values values;
  if (data.GetWrapMode() == FlexWrapMode::kWrapReverse) {
    values.push_back(ValueOf(data.GetWrapMode(), style));
  }
  values.push_back(KeywordValue(CssValueId::kBalance));
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const StyleSelfAlignmentData& data,
                                      const ComputedStyle& style) {
  const ItemPosition position = data.GetComputedPosition();
  if (data.PositionType() == ItemPositionType::kLegacy) {
    return DistinctPair(KeywordValue(CssValueId::kLegacy),
                        ValueOf(position, style));
  }
  switch (position) {
    case ItemPosition::kLastBaseline:
      return DistinctPair(KeywordValue(CssValueId::kLast),
                          KeywordValue(CssValueId::kBaseline));
    case ItemPosition::kLegacy:
      return KeywordValue(CssValueId::kNormal);
    default:
      if (position >= ItemPosition::kCenter &&
          data.Overflow() != OverflowAlignment::kDefault) {
        return DistinctPair(ValueOf(data.Overflow(), style),
                            ValueOf(position, style));
      }
      return ValueOf(position, style);
  }
}

scoped_refptr<const CssValue> ValueOf(const std::optional<Length>& gap,
                                      const ComputedStyle& style) {
  return gap ? ValueOf(*gap, style) : KeywordValue(CssValueId::kNormal);
}

scoped_refptr<const CssValue> ContainerTypeValue(unsigned container_type,
                                                 const ComputedStyle& style) {
  if (container_type == kContainerTypeNormal) {
    return KeywordValue(CssValueId::kNormal);
  }
  Values values;
  if (container_type & kContainerTypeBlockSize) {
    values.push_back(KeywordValue(CssValueId::kSize));
  } else if (container_type & kContainerTypeInlineSize) {
    values.push_back(KeywordValue(CssValueId::kInlineSize));
  }
  if (container_type & kContainerTypeScrollState) {
    values.push_back(KeywordValue(CssValueId::kScrollState));
  }
  if (container_type & kContainerTypeAnchored) {
    values.push_back(KeywordValue(CssValueId::kAnchored));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ContainmentValue(unsigned containment,
                                               const ComputedStyle& style) {
  switch (containment) {
    case kContainsNone:
      return NoneValue();
    case kContainsStrict:
      return KeywordValue(CssValueId::kStrict);
    case kContainsContent:
      return KeywordValue(CssValueId::kContent);
    default:
      break;
  }
  Values values;
  if (containment & kContainsBlockSize) {
    values.push_back(KeywordValue(CssValueId::kSize));
  } else if (containment & kContainsInlineSize) {
    values.push_back(KeywordValue(CssValueId::kInlineSize));
  }
  if (containment & kContainsLayout) {
    values.push_back(KeywordValue(CssValueId::kLayout));
  }
  if (containment & kContainsStyle) {
    values.push_back(KeywordValue(CssValueId::kStyle));
  }
  if (containment & kContainsPaint) {
    values.push_back(KeywordValue(CssValueId::kPaint));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> NameOrAuto(
    const std::optional<std::u16string>& name,
    const ComputedStyle& style) {
  return name ? NameValue(*name) : AutoValue();
}

scoped_refptr<const CssValue> ValueOf(const ComputedGridTemplateAreas* areas,
                                      const ComputedStyle& style) {
  return areas ? base::MakeRefCounted<CssGridTemplateAreasValue>(
                     areas->Areas(), areas->RowCount(), areas->ColumnCount())
               : NoneValue();
}

scoped_refptr<const CssValue> ValueOf(const ComputedGridTrackList* list,
                                      const ComputedStyle& style) {
  // A grid that repeats a track of intrinsic size as often as it fits has none.
  if (!list || (!list->is_subgrid && list->track_list.Repeaters().empty()) ||
      list->track_list.HasIntrinsicSizedRepeater()) {
    return NoneValue();
  }
  return GridTrackListWriter(*list, /*has_box=*/false, style).Write();
}

scoped_refptr<const CssValue> ValueOfUsedGridTracks(
    const ComputedGridTrackList& list,
    const UsedGridTracks& tracks,
    const ComputedStyle& style) {
  return HasNoUsedGridTracks(list, tracks)
             ? NoneValue()
             : UsedGridTrackListWriter(list, tracks, style).Write();
}

scoped_refptr<const CssValue> ValueOf(GridAutoFlow flow,
                                      const ComputedStyle& style) {
  switch (flow) {
    case kAutoFlowRow:
      return KeywordValue(CssValueId::kRow);
    case kAutoFlowColumn:
      return KeywordValue(CssValueId::kColumn);
    case kAutoFlowRowDense:
      return KeywordValue(CssValueId::kDense);
    case kAutoFlowColumnDense:
      return SpaceSeparated({KeywordValue(CssValueId::kColumn),
                             KeywordValue(CssValueId::kDense)});
  }
  NOTREACHED();
}

scoped_refptr<const CssValue> ValueOf(const GridPosition& position,
                                      const ComputedStyle& style) {
  switch (position.GetType()) {
    case GridPosition::Type::kAuto:
      return AutoValue();
    case GridPosition::Type::kNamedArea:
      return NameValue(*position.Name());
    case GridPosition::Type::kExplicit:
    case GridPosition::Type::kSpan:
      break;
  }
  Values values;
  if (position.GetType() == GridPosition::Type::kSpan) {
    values.push_back(KeywordValue(CssValueId::kSpan));
  }
  if (position.GetType() == GridPosition::Type::kExplicit ||
      position.Position() != 1 || !position.Name()) {
    values.push_back(NumberValue(position.Position()));
  }
  if (position.Name()) {
    values.push_back(NameValue(*position.Name()));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const GridTrackList& list,
                                      const ComputedStyle& style) {
  Values values;
  for (const GridTrackSize& size : list.Repeaters().front().track_sizes) {
    values.push_back(ValueOfTrackSize(size, style));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const GapDataList<EBorderStyle>& styles,
                                      const ComputedStyle& style) {
  return ValueOfGapDataList(styles, style);
}

scoped_refptr<const CssValue> ValueOf(const GapDataList<StyleColor>& colors,
                                      const ComputedStyle& style) {
  return ValueOfGapDataList(colors, style);
}

scoped_refptr<const CssValue> ValueOf(const GapDataList<int>& widths,
                                      const ComputedStyle& style) {
  return ValueOfGapDataList(widths, style);
}

scoped_refptr<const CssValue> ValueOf(const PositionArea& area,
                                      const ComputedStyle& style) {
  using css_parsing_utils::IsRepeatedPositionAreaValue;
  if (area.IsNone()) {
    return NoneValue();
  }
  CssValueId first = area.First().ToKeyword();
  CssValueId second = area.Second().ToKeyword();
  if (first == second && IsRepeatedPositionAreaValue(first)) {
    return KeywordValue(first);
  }
  const bool is_first_all = first == CssValueId::kSpanAll;
  const bool is_second_all = second == CssValueId::kSpanAll;
  if (is_first_all || is_second_all) {
    // A keyword of one axis leaves the other one whole.
    first = KeywordOfOneAxis(first, &AxisKeywords::block);
    second = KeywordOfOneAxis(second, &AxisKeywords::inline_);
    if (is_second_all && !IsRepeatedPositionAreaValue(first)) {
      return KeywordValue(first);
    }
    if (is_first_all && !IsRepeatedPositionAreaValue(second)) {
      return KeywordValue(second);
    }
  } else {
    first = KeywordOfEitherAxis(first);
    second = KeywordOfEitherAxis(second);
  }
  return DistinctPair(KeywordValue(first), KeywordValue(second));
}

scoped_refptr<const CssValue> ValueOf(const PositionTryFallbacks* fallbacks,
                                      const ComputedStyle& style) {
  if (!fallbacks) {
    return NoneValue();
  }
  Values values;
  for (const PositionTryFallback& fallback : fallbacks->Fallbacks()) {
    if (!fallback.position_area.IsNone()) {
      values.push_back(ValueOf(fallback.position_area, style));
      continue;
    }
    Values parts;
    if (!fallback.rule_name.name.empty()) {
      parts.push_back(NameValue(fallback.rule_name.name));
    }
    for (const TryTactic tactic : fallback.tactics) {
      if (tactic != TryTactic::kNone) {
        parts.push_back(ValueOf(tactic, style));
      }
    }
    values.push_back(SpaceSeparated(std::move(parts)));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(PositionVisibility visibility,
                                      const ComputedStyle& style) {
  Values values;
  const auto add = [&](PositionVisibility flag, CssValueId keyword) {
    if ((visibility & flag) == flag) {
      values.push_back(KeywordValue(keyword));
    }
  };
  add(PositionVisibility::kAnchorValid, CssValueId::kAnchorValid);
  add(PositionVisibility::kAnchorVisible, CssValueId::kAnchorVisible);
  add(PositionVisibility::kNoOverflow, CssValueId::kNoOverflow);
  return values.empty() ? KeywordValue(CssValueId::kAlways)
                        : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const StyleKeywordOrName& value,
                                      const ComputedStyle& style) {
  return value.Keyword() == CssValueId::kInvalid
             ? NameValue(value.Name().name)
             : KeywordValue(value.Keyword());
}

scoped_refptr<const CssValue> ValueOf(const StyleNameList* names,
                                      const ComputedStyle& style) {
  return names ? CommaSeparated(NameValues(names->Names())) : NoneValue();
}

scoped_refptr<const CssValue> ValueOf(const StyleNameScope& scope,
                                      const ComputedStyle& style) {
  switch (scope.GetType()) {
    case StyleNameScope::Type::kNone:
      return NoneValue();
    case StyleNameScope::Type::kAll:
      return KeywordValue(CssValueId::kAll);
    case StyleNameScope::Type::kNames:
      return CommaSeparated(NameValues(scope.Names()));
  }
  NOTREACHED();
}

scoped_refptr<const CssValue> SpaceSeparatedNames(
    const std::vector<std::u16string>& names,
    const ComputedStyle& style) {
  return names.empty() ? NoneValue() : SpaceSeparated(NameValues(names));
}

scoped_refptr<const CssValue> SpaceSeparatedNames(const StyleNameList* names,
                                                  const ComputedStyle& style) {
  return names ? SpaceSeparatedNames(names->Names(), style) : NoneValue();
}

scoped_refptr<const CssValue> ScrollbarGutterValue(unsigned gutter,
                                                   const ComputedStyle& style) {
  if (gutter == kScrollbarGutterAuto) {
    return AutoValue();
  }
  // As Blink, a keyword alone, which the Typed OM gives as a CSSKeywordValue,
  // and a list only with both-edges.
  if (!(gutter & kScrollbarGutterBothEdges)) {
    return KeywordValue(CssValueId::kStable);
  }
  return SpaceSeparated({KeywordValue(CssValueId::kStable),
                         KeywordValue(CssValueId::kBothEdges)});
}

scoped_refptr<const CssValue> ValueOf(TouchAction action,
                                      const ComputedStyle& style) {
  switch (action) {
    case TouchAction::kNone:
      return NoneValue();
    case TouchAction::kAuto:
      return AutoValue();
    case TouchAction::kManipulation:
      return KeywordValue(CssValueId::kManipulation);
    default:
      break;
  }
  Values values;
  // The first flag of `both` and the other one, or both.
  const auto add_axis = [&](TouchAction both, CssValueId both_keyword,
                            TouchAction first, CssValueId first_keyword,
                            CssValueId second_keyword) {
    const TouchAction of_axis = action & both;
    if (of_axis != TouchAction::kNone) {
      values.push_back(KeywordValue(of_axis == both    ? both_keyword
                                    : of_axis == first ? first_keyword
                                                       : second_keyword));
    }
  };
  add_axis(TouchAction::kPanX, CssValueId::kPanX, TouchAction::kPanLeft,
           CssValueId::kPanLeft, CssValueId::kPanRight);
  add_axis(TouchAction::kPanY, CssValueId::kPanY, TouchAction::kPanUp,
           CssValueId::kPanUp, CssValueId::kPanDown);
  if ((action & TouchAction::kPinchZoom) != TouchAction::kNone) {
    values.push_back(KeywordValue(CssValueId::kPinchZoom));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const ScrollSnapAlign& align,
                                      const ComputedStyle& style) {
  return DistinctPair(ValueOf(align.block, style),
                      ValueOf(align.inline_, style));
}

scoped_refptr<const CssValue> ValueOf(const ScrollSnapType& type,
                                      const ComputedStyle& style) {
  if (type.is_none) {
    return NoneValue();
  }
  if (type.strictness == SnapStrictness::kProximity) {
    return ValueOf(type.axis, style);
  }
  return DistinctPair(ValueOf(type.axis, style),
                      ValueOf(type.strictness, style));
}

// An empty list gives the initial value, a list, as the InitialValue() of
// Blink's ScrollTimelineAxis and ViewTimelineAxis has it, which the converter
// takes back where a zoom change applies the parent's value again.
scoped_refptr<const CssValue> ValueOf(const std::vector<TimelineAxis>& axes,
                                      const ComputedStyle& style) {
  if (axes.empty()) {
    return InitialCssValue(CssPropertyId::kViewTimelineAxis);
  }
  Values values;
  for (const TimelineAxis axis : axes) {
    values.push_back(ValueOf(axis, style));
  }
  return CommaSeparated(std::move(values));
}

// The same of ViewTimelineInset's.
scoped_refptr<const CssValue> ValueOf(const std::vector<TimelineInset>& insets,
                                      const ComputedStyle& style) {
  if (insets.empty()) {
    return InitialCssValue(CssPropertyId::kViewTimelineInset);
  }
  Values values;
  for (const TimelineInset& inset : insets) {
    values.push_back(ValueOfTimelineInset(inset, style));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> AnimationPartValue(
    const StyleAnimationData* data,
    StyleAnimationData::Part part) {
  if (part == Part::kProperty) {
    // ComputedStyleUtils::ValueForTransitionProperty().
    if (!data) {
      return CommaSeparated({KeywordValue(CssValueId::kAll)});
    }
    const AnimationParts transitions(data);
    Values values;
    for (size_t i = 0; i < transitions.Count(part); ++i) {
      values.push_back(TransitionPropertyItem(*transitions.Item(part, i)));
    }
    return CommaSeparated(std::move(values));
  }
  if (const CssValue* const value = StyleAnimationData::ValueOf(data, part)) {
    return base::WrapRefCounted(value);
  }
  return CommaSeparated({InitialAnimationPart(part)});
}

scoped_refptr<const CssValue> TimeOrNormal(std::optional<double> seconds,
                                           const ComputedStyle& style) {
  if (!seconds) {
    return KeywordValue(CssValueId::kNormal);
  }
  return CssNumericLiteralValue::Create(*seconds, CssUnit::kSeconds);
}

scoped_refptr<const CssValue> ValueOf(const StyleWillChangeData* will_change,
                                      const ComputedStyle& style) {
  if (!will_change) {
    return CommaSeparated({AutoValue()});
  }
  Values values;
  for (const std::u16string& value : will_change->Values()) {
    if (base::EqualsCaseInsensitiveASCII(value, "contents")) {
      values.push_back(KeywordValue(CssValueId::kContents));
    } else if (base::EqualsCaseInsensitiveASCII(value, "scroll-position")) {
      values.push_back(KeywordValue(CssValueId::kScrollPosition));
    } else {
      values.push_back(NameValue(value));
    }
  }
  return CommaSeparated(std::move(values));
}

}  // namespace computed_value_conversion

namespace computed_value_functions {

scoped_refptr<const CssValue> ValueOfAnimationDuration(
    const ComputedStyle& style,
    CssValuePhase phase) {
  const AnimationParts animations(style.Animations());
  scoped_refptr<const CssValue> value =
      computed_value_conversion::AnimationPartValue(style.Animations(),
                                                    Part::kDuration);
  // For pages that know no timelines, of which `auto` depends:
  // https://drafts.csswg.org/css-animations-2/#animation-duration
  if (phase != CssValuePhase::kResolvedValue ||
      !animations.HasSingleInitial(Part::kTimeline)) {
    return value;
  }
  Values durations;
  for (const scoped_refptr<const CssValue>& duration :
       To<CssValueList>(*value)) {
    durations.push_back(
        IsKeyword(*duration, CssValueId::kAuto)
            ? CssNumericLiteralValue::Create(0, CssUnit::kSeconds)
            : duration);
  }
  return CommaSeparated(std::move(durations));
}

scoped_refptr<const CssValue> ValueOfAnimationShorthand(
    const ComputedStyle& style) {
  const AnimationParts animations(style.Animations());
  // What the shorthand resets and has no words for.
  if (!animations.HasSingleInitial(Part::kTimeline) ||
      !animations.HasSingleInitial(Part::kRangeStart) ||
      !animations.HasSingleInitial(Part::kRangeEnd)) {
    return nullptr;
  }
  Values values;
  for (size_t i = 0; i < animations.Count(Part::kName); ++i) {
    const scoped_refptr<const CssValue> name = animations.Item(Part::kName, i);
    const std::optional<Part> conflict = PartThatNameLooksLike(*name);
    Values animation;
    const bool has_delay = !animations.IsInitial(Part::kDelayStart, i);
    if (!animations.IsInitial(Part::kDuration, i)) {
      animation.push_back(animations.Item(Part::kDuration, i));
    }
    const auto add = [&](Part part) {
      if (!animations.IsInitial(part, i) || conflict == part) {
        animation.push_back(animations.Item(part, i));
      }
    };
    add(Part::kTimingFunction);
    if (has_delay) {
      // The first time in the shorthand is the duration.
      if (animations.IsInitial(Part::kDuration, i)) {
        animation.push_back(
            CssNumericLiteralValue::Create(0, CssUnit::kSeconds));
      }
      animation.push_back(animations.Item(Part::kDelayStart, i));
    }
    add(Part::kIterationCount);
    add(Part::kDirection);
    add(Part::kFillMode);
    add(Part::kPlayState);
    if (!IsKeyword(*name, CssValueId::kNone) || animation.empty()) {
      animation.push_back(name);
    }
    values.push_back(SpaceSeparated(std::move(animation)));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfAnimationRangeShorthand(
    const ComputedStyle& style,
    StyleAnimationData::Part start_part,
    StyleAnimationData::Part end_part) {
  const AnimationParts animations(style.Animations());
  const size_t count = animations.Count(start_part);
  if (animations.Count(end_part) != count) {
    return nullptr;
  }
  const bool is_active_range =
      start_part == Part::kTimelineTriggerActiveRangeStart;
  Values values;
  for (size_t i = 0; i < count; ++i) {
    values.push_back(RangeValue(animations.Item(start_part, i),
                                animations.Item(end_part, i), is_active_range));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfColumnsShorthand(
    const ComputedStyle& style,
    CssValuePhase phase) {
  Values values;
  for (const CssPropertyId longhand :
       {CssPropertyId::kColumnWidth, CssPropertyId::kColumnCount}) {
    scoped_refptr<const CssValue> value = ComputedValue(longhand, style, phase);
    if (!IsKeyword(*value, CssValueId::kAuto)) {
      values.push_back(std::move(value));
    }
  }
  scoped_refptr<const CssValue> columns =
      values.empty()       ? AutoValue()
      : values.size() == 1 ? std::move(values[0])
                           : SpaceSeparated(std::move(values));
  scoped_refptr<const CssValue> height =
      ComputedValue(CssPropertyId::kColumnHeight, style, phase);
  if (IsKeyword(*height, CssValueId::kAuto)) {
    return columns;
  }
  return SlashSeparated({std::move(columns), std::move(height)});
}

scoped_refptr<const CssValue> ValueOfContainerShorthand(
    const ComputedStyle& style,
    CssValuePhase phase) {
  Values values = {ComputedValue(CssPropertyId::kContainerName, style, phase)};
  scoped_refptr<const CssValue> type =
      ComputedValue(CssPropertyId::kContainerType, style, phase);
  if (!IsKeyword(*type, CssValueId::kNormal)) {
    values.push_back(std::move(type));
  }
  return SlashSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfGridAreaShorthand(
    const ComputedStyle& style) {
  scoped_refptr<const CssValue> row_start =
      ValueOf(style.GridRowStart(), style);
  scoped_refptr<const CssValue> column_start =
      ValueOf(style.GridColumnStart(), style);
  scoped_refptr<const CssValue> row_end = ValueOf(style.GridRowEnd(), style);
  scoped_refptr<const CssValue> column_end =
      ValueOf(style.GridColumnEnd(), style);
  const bool has_column_end = NeedsGridLineEnd(*column_start, *column_end);
  const bool has_row_end =
      has_column_end || NeedsGridLineEnd(*row_start, *row_end);
  const bool has_column_start =
      has_row_end || NeedsGridLineEnd(*row_start, *column_start);
  Values values = {std::move(row_start)};
  if (has_column_start) {
    values.push_back(std::move(column_start));
  }
  if (has_row_end) {
    values.push_back(std::move(row_end));
  }
  if (has_column_end) {
    values.push_back(std::move(column_end));
  }
  return SlashSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfGridLineShorthand(
    const GridPosition& start,
    const GridPosition& end,
    const ComputedStyle& style) {
  scoped_refptr<const CssValue> end_value = ValueOf(end, style);
  Values values = {ValueOf(start, style)};
  if (NeedsGridLineEnd(*values[0], *end_value)) {
    values.push_back(std::move(end_value));
  }
  return SlashSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfGridTemplateShorthand(
    const ComputedStyle& style,
    const UsedLengths* used_lengths) {
  // Unlike its longhands, the shorthand has the tracks as they are computed,
  // but for implicit ones, which have no other value than the used one.
  const auto value_of = [&style, used_lengths](
                            CssPropertyId longhand,
                            const ComputedGridTrackList& list) {
    const std::optional<UsedGridTracks> tracks =
        used_lengths ? used_lengths->GridTracksOf(longhand) : std::nullopt;
    if (!tracks) {
      return ValueOf(&list, style);
    }
    return HasNoUsedGridTracks(list, *tracks) ||
                   list.track_list.Repeaters().empty()
               ? computed_value_conversion::ValueOfUsedGridTracks(list, *tracks,
                                                                  style)
               : GridTrackListWriter(list, /*has_box=*/true, style).Write();
  };
  scoped_refptr<const CssValue> rows =
      value_of(CssPropertyId::kGridTemplateRows, style.GridTemplateRows());
  scoped_refptr<const CssValue> columns = value_of(
      CssPropertyId::kGridTemplateColumns, style.GridTemplateColumns());
  const ComputedGridTemplateAreas* const areas = style.GridTemplateAreas();
  const bool has_rows = !IsKeyword(*rows, CssValueId::kNone);
  const bool has_columns = !IsKeyword(*columns, CssValueId::kNone);
  Values values;
  if (!areas) {
    values.push_back(std::move(rows));
    if (has_rows || has_columns) {
      values.push_back(std::move(columns));
    }
    return SlashSeparated(std::move(values));
  }
  // Each row of the areas goes with a track, which repeat() cannot say.
  if (!has_rows || HasGridRepeat(*rows) || HasGridRepeat(*columns)) {
    return SlashSeparated(std::move(values));
  }
  const std::vector<std::u16string> row_texts =
      base::MakeRefCounted<CssGridTemplateAreasValue>(
          areas->Areas(), areas->RowCount(), areas->ColumnCount())
          ->RowTexts();
  Values row_values;
  size_t row = 0;
  for (const scoped_refptr<const CssValue>& track : To<CssValueList>(*rows)) {
    if (CssGridLineNamesValue::Is(*track)) {
      row_values.push_back(track);
      continue;
    }
    if (row < row_texts.size()) {
      row_values.push_back(
          base::MakeRefCounted<CssStringValue>(row_texts[row]));
    }
    ++row;
    if (!IsKeyword(*track, CssValueId::kAuto)) {
      row_values.push_back(track);
    }
  }
  if (row != row_texts.size()) {
    return SlashSeparated(std::move(values));
  }
  values.push_back(SpaceSeparated(std::move(row_values)));
  if (has_columns) {
    values.push_back(std::move(columns));
  }
  return SlashSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfPositionTryShorthand(
    const ComputedStyle& style) {
  Values values;
  if (style.PositionTryOrder() != EPositionTryOrder::kNormal) {
    values.push_back(ValueOf(style.PositionTryOrder(), style));
  }
  values.push_back(ValueOf(style.GetPositionTryFallbacks(), style));
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfRuleShorthand(CssPropertyId width_property,
                                                   CssPropertyId style_property,
                                                   CssPropertyId color_property,
                                                   const ComputedStyle& style,
                                                   CssValuePhase phase) {
  const scoped_refptr<const CssValue> width_list =
      ComputedValue(width_property, style, phase);
  const scoped_refptr<const CssValue> style_list =
      ComputedValue(style_property, style, phase);
  const scoped_refptr<const CssValue> color_list =
      ComputedValue(color_property, style, phase);
  const auto& widths = To<CssValueList>(*width_list);
  const auto& styles = To<CssValueList>(*style_list);
  const auto& colors = To<CssValueList>(*color_list);
  if (widths.size() != styles.size() || widths.size() != colors.size()) {
    return nullptr;
  }
  Values values;
  for (size_t i = 0; i < widths.size(); ++i) {
    const auto* const width = DynamicTo<CssRepeatValue>(&widths.Item(i));
    const auto* const line_style = DynamicTo<CssRepeatValue>(&styles.Item(i));
    const auto* const color = DynamicTo<CssRepeatValue>(&colors.Item(i));
    if (!width && !line_style && !color) {
      values.push_back(
          GapRuleValue(widths.Item(i), styles.Item(i), colors.Item(i)));
      continue;
    }
    // Each of the three repeats as often as the others, or none does.
    if (!width || !line_style || !color ||
        !base::ValuesEquivalent(width->Repetitions(),
                                line_style->Repetitions()) ||
        !base::ValuesEquivalent(width->Repetitions(), color->Repetitions()) ||
        width->Values().size() != line_style->Values().size() ||
        width->Values().size() != color->Values().size()) {
      return nullptr;
    }
    Values rules;
    for (size_t j = 0; j < width->Values().size(); ++j) {
      rules.push_back(GapRuleValue(width->Values().Item(j),
                                   line_style->Values().Item(j),
                                   color->Values().Item(j)));
    }
    values.push_back(base::MakeRefCounted<CssRepeatValue>(
        base::WrapRefCounted(width->Repetitions()),
        base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                           std::move(rules))));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfScrollTimelineShorthand(
    const ComputedStyle& style) {
  return TimelineShorthandValue(style.ScrollTimelineName(),
                                style.ScrollTimelineAxis(),
                                /*insets=*/nullptr, style);
}

scoped_refptr<const CssValue> ValueOfTimelineTriggerShorthand(
    const ComputedStyle& style) {
  if (!style.Animations()) {
    return NoneValue();
  }
  const AnimationParts animations(style.Animations());
  Values values;
  for (size_t i = 0; i < animations.Count(Part::kTimelineTriggerName); ++i) {
    Values activation;
    for (const Part part :
         {Part::kTimelineTriggerName, Part::kTimelineTriggerSource}) {
      if (!animations.IsInitial(part, i)) {
        activation.push_back(animations.Item(part, i));
      }
    }
    scoped_refptr<const CssValueList> activation_range = RangeValue(
        animations.Item(Part::kTimelineTriggerActivationRangeStart, i),
        animations.Item(Part::kTimelineTriggerActivationRangeEnd, i),
        /*is_active_range=*/false);
    if (activation_range->size() != 1 ||
        !IsKeyword(activation_range->First(), CssValueId::kNormal)) {
      activation.push_back(std::move(activation_range));
    }
    Values trigger = {SpaceSeparated(std::move(activation))};
    scoped_refptr<const CssValueList> active_range =
        RangeValue(animations.Item(Part::kTimelineTriggerActiveRangeStart, i),
                   animations.Item(Part::kTimelineTriggerActiveRangeEnd, i),
                   /*is_active_range=*/true);
    if (active_range->size() != 1 ||
        !IsKeyword(active_range->First(), CssValueId::kAuto)) {
      trigger.push_back(std::move(active_range));
    }
    values.push_back(SlashSeparated(std::move(trigger)));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfTransitionShorthand(
    const ComputedStyle& style) {
  if (!style.Transitions()) {
    return SpaceSeparated({KeywordValue(CssValueId::kAll)});
  }
  const AnimationParts transitions(style.Transitions());
  Values values;
  for (size_t i = 0; i < transitions.Count(Part::kProperty); ++i) {
    Values transition;
    if (!transitions.IsInitial(Part::kProperty, i)) {
      transition.push_back(
          TransitionPropertyItem(*transitions.Item(Part::kProperty, i)));
    }
    const bool has_delay = !transitions.IsInitial(Part::kDelayStart, i);
    // The first time in the shorthand is the duration.
    if (has_delay || !transitions.IsInitial(Part::kTransitionDuration, i)) {
      transition.push_back(transitions.Item(Part::kTransitionDuration, i));
    }
    if (!transitions.IsInitial(Part::kTimingFunction, i)) {
      transition.push_back(transitions.Item(Part::kTimingFunction, i));
    }
    if (has_delay) {
      transition.push_back(transitions.Item(Part::kDelayStart, i));
    }
    if (!transitions.IsInitial(Part::kBehavior, i)) {
      transition.push_back(transitions.Item(Part::kBehavior, i));
    }
    if (transition.empty()) {
      transition.push_back(
          TransitionPropertyItem(*InitialAnimationPart(Part::kProperty)));
    }
    values.push_back(SpaceSeparated(std::move(transition)));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfViewTimelineShorthand(
    const ComputedStyle& style) {
  return TimelineShorthandValue(style.ViewTimelineName(),
                                style.ViewTimelineAxis(),
                                &style.ViewTimelineInset(), style);
}

scoped_refptr<const CssValue> ValueOfPageBreak(EBreakBetween value) {
  switch (value) {
    case EBreakBetween::kAvoidColumn:
    case EBreakBetween::kAvoidPage:
    case EBreakBetween::kColumn:
    case EBreakBetween::kRecto:
    case EBreakBetween::kVerso:
      return nullptr;
    case EBreakBetween::kPage:
      return KeywordValue(CssValueId::kAlways);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

scoped_refptr<const CssValue> ValueOfPageBreak(EBreakInside value) {
  switch (value) {
    case EBreakInside::kAvoidColumn:
      return nullptr;
    case EBreakInside::kAvoidPage:
      return KeywordValue(CssValueId::kAvoid);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakBetween value) {
  switch (value) {
    case EBreakBetween::kAvoidPage:
    case EBreakBetween::kLeft:
    case EBreakBetween::kPage:
    case EBreakBetween::kRecto:
    case EBreakBetween::kRight:
    case EBreakBetween::kVerso:
      return nullptr;
    case EBreakBetween::kColumn:
      return KeywordValue(CssValueId::kAlways);
    case EBreakBetween::kAvoidColumn:
      return KeywordValue(CssValueId::kAvoid);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakInside value) {
  switch (value) {
    case EBreakInside::kAvoidPage:
      return nullptr;
    case EBreakInside::kAvoidColumn:
      return KeywordValue(CssValueId::kAvoid);
    default:
      return KeywordValue(ToKeyword(value));
  }
}

}  // namespace computed_value_functions

}  // namespace mitto
