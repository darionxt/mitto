// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2011 Research In Motion Limited. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/style_property_serializer.h"

#include <stddef.h>

#include <algorithm>
#include <bitset>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/raw_span.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_grid_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_pending_substitution_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_repeat_style_value.h"
#include "mitto/css/css_repeat_value.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/css/white_space.h"

namespace mitto {

namespace {

using PropertyIdSet = std::bitset<kLastCssPropertyId + 1>;

size_t IndexOf(CssPropertyId id) {
  return static_cast<size_t>(id);
}

std::u16string NameOf(CssValueId id) {
  return base::ASCIIToUTF16(CssValueName(id));
}

bool IsInitial(const CssValue& value) {
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(&value);
  return keyword && keyword->value_id() == CssValueId::kInitial;
}

bool IsKeyword(const CssValue& value, CssValueId id) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  return keyword && keyword->value_id() == id;
}

// The keyword that `value` is, or `initial` for the CSS-wide keyword `initial`.
CssValueId KeywordOf(const CssValue& value, CssValueId initial) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  if (keyword) {
    return keyword->value_id();
  }
  DCHECK(IsInitial(value));
  return initial;
}

void AppendWithSpace(std::u16string_view text, std::u16string& result) {
  if (!result.empty()) {
    result += u' ';
  }
  result += text;
}

// One to four values, such as a margin's, without the last ones that repeat
// those of the opposite sides or corners.
std::u16string SerializeFourValues(const CssValue& top,
                                   const CssValue& right,
                                   const CssValue& bottom,
                                   const CssValue& left) {
  const bool show_left = !(right == left);
  const bool show_bottom = !(top == bottom) || show_left;
  const bool show_right = !(top == right) || show_bottom;
  std::u16string result = top.CssText();
  if (show_right) {
    result += u' ' + right.CssText();
  }
  if (show_bottom) {
    result += u' ' + bottom.CssText();
  }
  if (show_left) {
    result += u' ' + left.CssText();
  }
  return result;
}

// A border's width, style and color, without those that are initial. Blink
// leaves nothing of `border-top: none`, whose longhands then stand for
// themselves.
std::u16string SerializeBorderValues(const std::u16string& width,
                                     const std::u16string& style,
                                     const std::u16string& color) {
  std::u16string result;
  if (width != u"medium") {
    AppendWithSpace(width, result);
  }
  if (style != u"none") {
    AppendWithSpace(style, result);
  }
  if (color != u"currentcolor") {
    AppendWithSpace(color, result);
  }
  return result;
}

// The keyword that a percentage of font-stretch is, as the `font` shorthand
// takes only those, or nothing if it is none.
std::optional<CssValueId> FontStretchKeyword(const CssValue& value) {
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value)) {
    return keyword->value_id();
  }
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  const std::optional<double> percentage =
      primitive ? primitive->GetValueIfKnown() : std::nullopt;
  if (percentage == 50) {
    return CssValueId::kUltraCondensed;
  }
  if (percentage == 62.5) {
    return CssValueId::kExtraCondensed;
  }
  if (percentage == 75) {
    return CssValueId::kCondensed;
  }
  if (percentage == 87.5) {
    return CssValueId::kSemiCondensed;
  }
  if (percentage == 100) {
    return CssValueId::kNormal;
  }
  if (percentage == 112.5) {
    return CssValueId::kSemiExpanded;
  }
  if (percentage == 125) {
    return CssValueId::kExpanded;
  }
  if (percentage == 150) {
    return CssValueId::kExtraExpanded;
  }
  if (percentage == 200) {
    return CssValueId::kUltraExpanded;
  }
  return std::nullopt;
}

bool IsZero(const CssValue& value) {
  const auto* const number = DynamicTo<CssNumericLiteralValue>(&value);
  return number && number->DoubleValue() == 0;
}

bool IsZeroPercent(const CssValue& value) {
  return IsZero(value) && To<CssNumericLiteralValue>(value).IsPercentage();
}

// mask-origin and mask-clip, as `mask` has them in one or two keywords.
void AppendMaskBoxes(CssValueId origin,
                     CssValueId clip,
                     std::u16string& result) {
  if (origin == CssValueId::kBorderBox && clip == CssValueId::kBorderBox) {
    return;
  }
  // mask-origin has no `no-clip`, so that this alone is the clip.
  if (origin != CssValueId::kBorderBox || clip != CssValueId::kNoClip) {
    AppendWithSpace(base::ASCIIToUTF16(CssValueName(origin)), result);
  }
  if (origin != clip) {
    AppendWithSpace(base::ASCIIToUTF16(CssValueName(clip)), result);
  }
}

// Whether `mask` sets the longhand to `value` where it does not say it.
bool IsImpliedByMask(CssPropertyId longhand, const CssValue& value) {
  switch (longhand) {
    case CssPropertyId::kMaskImage:
      return IsKeyword(value, CssValueId::kNone);
    case CssPropertyId::kMaskComposite:
      return IsKeyword(value, CssValueId::kAdd);
    case CssPropertyId::kMaskMode:
      return IsKeyword(value, CssValueId::kMatchSource);
    case CssPropertyId::kMaskRepeat: {
      const auto* const repeat = DynamicTo<CssRepeatStyleValue>(&value);
      return repeat && repeat->X() == CssValueId::kRepeat &&
             repeat->Y() == CssValueId::kRepeat;
    }
    case CssPropertyId::kMaskSize:
      return IsKeyword(value, CssValueId::kAuto);
    default:
      return false;
  }
}

// Whether `transition` sets the longhand to `value` where it does not say it.
bool IsImpliedByTransition(CssPropertyId longhand, const CssValue& value) {
  switch (longhand) {
    case CssPropertyId::kTransitionBehavior:
      return IsKeyword(value, CssValueId::kNormal);
    case CssPropertyId::kTransitionDelay:
    case CssPropertyId::kTransitionDuration:
      return IsZero(value);
    case CssPropertyId::kTransitionTimingFunction:
      return IsKeyword(value, CssValueId::kEase);
    case CssPropertyId::kTransitionProperty: {
      const auto* const name = DynamicTo<CssCustomIdentValue>(&value);
      return IsKeyword(value, CssValueId::kAll) ||
             (name && name->IsKnownPropertyId() &&
              name->ValueAsPropertyId() == CssPropertyId::kAll);
    }
    default:
      return false;
  }
}

// The longhands that `animation` resets but cannot set.
bool IsResetByAnimation(CssPropertyId longhand) {
  return longhand == CssPropertyId::kAnimationTimeline ||
         longhand == CssPropertyId::kAnimationRangeStart ||
         longhand == CssPropertyId::kAnimationRangeEnd;
}

// The name of a point on a timeline, such as `cover`, or kNormal, and how far
// behind it the point is in percent: `initial` if it does not say, and -1 if
// it says it in another unit.
struct TimelinePoint {
  CssValueId name = CssValueId::kNormal;
  double percent;

  bool operator==(const TimelinePoint&) const = default;
};

TimelinePoint TimelinePointOf(const CssValue& value, double initial) {
  TimelinePoint point{.percent = initial};
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return point;
  }
  const auto* const name = DynamicTo<CssIdentifierValue>(&list->First());
  if (name) {
    point.name = name->value_id();
    if (list->size() == 1) {
      return point;
    }
  }
  const auto& offset = To<CssPrimitiveValue>(list->Last());
  point.percent =
      offset.IsPercentage() ? offset.GetValueIfKnown().value_or(-1) : -1;
  return point;
}

// Whether a range's end is the one that it has if only `start` is written.
// https://github.com/w3c/csswg-drafts/issues/8438
bool IsImpliedRangeEnd(const CssValue& start, const CssValue& end) {
  return TimelinePointOf(end, 100) ==
         TimelinePoint{.name = TimelinePointOf(start, 0).name, .percent = 100};
}

// Whether `timeline-trigger` sets the longhand to `value` where it does not say
// it. `before` is what the longhand before it has for the same trigger.
bool IsImpliedByTimelineTrigger(CssPropertyId longhand,
                                const CssValue& value,
                                const CssValue* before) {
  switch (longhand) {
    case CssPropertyId::kTimelineTriggerName:
      return IsKeyword(value, CssValueId::kNone);
    case CssPropertyId::kTimelineTriggerSource:
    case CssPropertyId::kTimelineTriggerActiveRangeStart:
      return IsKeyword(value, CssValueId::kAuto);
    case CssPropertyId::kTimelineTriggerActivationRangeStart:
      return IsKeyword(value, CssValueId::kNormal);
    case CssPropertyId::kTimelineTriggerActivationRangeEnd:
      return IsKeyword(value, CssValueId::kNormal) ||
             IsImpliedRangeEnd(*before, value);
    case CssPropertyId::kTimelineTriggerActiveRangeEnd:
      return IsA<CssIdentifierValue>(value)
                 ? IsKeyword(value, CssValueId::kAuto)
                 : IsImpliedRangeEnd(*before, value);
    default:
      return false;
  }
}

// Whether the end of a grid line has to be written behind its start.
// https://drafts.csswg.org/css-grid-2/#placement-shorthands
bool NeedsGridLineEnd(const CssValue& start, const CssValue& end) {
  return IsA<CssValueList>(end) ||
         (!(end == start) && (IsA<CssCustomIdentValue>(start) ||
                              !IsKeyword(end, CssValueId::kAuto)));
}

bool HasGridRepeat(const CssValue& tracks) {
  const auto* const list = DynamicTo<CssValueList>(&tracks);
  return list && std::ranges::any_of(*list, [](const auto& track) {
           return IsA<CssGridAutoRepeatValue>(*track) ||
                  IsA<CssGridIntegerRepeatValue>(*track);
         });
}

// The value of grid-auto-rows or grid-auto-columns if `grid` has to say it.
const CssValueList* GridAutoTracks(const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  return list && (list->size() != 1 ||
                  !IsKeyword(list->First(), CssValueId::kAuto))
             ? list
             : nullptr;
}

bool HasKeyword(const CssValueList& list, CssValueId id) {
  return std::ranges::any_of(
      list, [&](const auto& value) { return IsKeyword(*value, id); });
}

// The items of a value that has one for each gap, or the value itself. The
// fast path of the parser makes no list of one value.
std::vector<const CssValue*> GapValues(const CssValue& value) {
  std::vector<const CssValue*> result;
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      result.push_back(item.get());
    }
  } else {
    result.push_back(&value);
  }
  return result;
}

// The rule of one gap.
std::u16string SerializeGapRule(const CssValue& width,
                                const CssValue& style,
                                const CssValue& color) {
  std::u16string result;
  if (!IsKeyword(width, CssValueId::kMedium) && !IsInitial(width)) {
    AppendWithSpace(width.CssText(), result);
  }
  if (!IsKeyword(style, CssValueId::kNone) && !IsInitial(style)) {
    AppendWithSpace(style.CssText(), result);
  }
  if (!IsKeyword(color, CssValueId::kCurrentcolor) && !IsInitial(color)) {
    AppendWithSpace(color.CssText(), result);
  }
  return result.empty() ? u"medium" : result;
}

// The rules that repeat, or nothing if the three do not repeat alike.
std::optional<std::u16string> SerializeRepeatedGapRules(
    const CssRepeatValue& width,
    const CssRepeatValue& style,
    const CssRepeatValue& color) {
  const size_t count = width.Values().size();
  if (!CssValuesEquivalent(width.Repetitions(), style.Repetitions()) ||
      !CssValuesEquivalent(width.Repetitions(), color.Repetitions()) ||
      style.Values().size() != count || color.Values().size() != count) {
    return std::nullopt;
  }
  std::u16string result = u"repeat(";
  result += width.IsAutoRepeat() ? u"auto" : width.Repetitions()->CssText();
  for (size_t i = 0; i < count; ++i) {
    result += u", ";
    result += SerializeGapRule(width.Values().Item(i), style.Values().Item(i),
                               color.Values().Item(i));
  }
  return result + u')';
}

// Whether the shorthand can be written with a longhand at `initial` next to
// others that are not. Blink names those that once set the longhands that their
// value leaves out to `initial`.
bool AllowsInitial(CssPropertyId shorthand) {
  switch (shorthand) {
    case CssPropertyId::kBackground:
    case CssPropertyId::kBorder:
    case CssPropertyId::kBorderBlock:
    case CssPropertyId::kBorderBlockEnd:
    case CssPropertyId::kBorderBlockStart:
    case CssPropertyId::kBorderBottom:
    case CssPropertyId::kBorderInline:
    case CssPropertyId::kBorderInlineEnd:
    case CssPropertyId::kBorderInlineStart:
    case CssPropertyId::kBorderLeft:
    case CssPropertyId::kBorderRight:
    case CssPropertyId::kBorderTop:
    case CssPropertyId::kColumnRule:
    case CssPropertyId::kColumns:
    case CssPropertyId::kGap:
    case CssPropertyId::kGridArea:
    case CssPropertyId::kGridColumn:
    case CssPropertyId::kGridRow:
    case CssPropertyId::kListStyle:
    case CssPropertyId::kMask:
    case CssPropertyId::kOutline:
    case CssPropertyId::kTextDecoration:
    case CssPropertyId::kTextEmphasis:
    case CssPropertyId::kTextWrap:
    case CssPropertyId::kWebkitTextStroke:
    case CssPropertyId::kWhiteSpace:
      return true;
    default:
      return false;
  }
}

// The longhands that `font` resets but cannot set: their initial keyword, and
// the kind of value, next to another keyword, that keeps the shorthand from
// being written.
struct FontReset {
  CssPropertyId id;
  CssValueId initial;
  std::optional<CssValue::Type> other;
};

constexpr FontReset kFontResets[] = {
    {CssPropertyId::kFontVariantLigatures, CssValueId::kNormal,
     CssValue::Type::kValueList},
    {CssPropertyId::kFontVariantNumeric, CssValueId::kNormal,
     CssValue::Type::kValueList},
    {CssPropertyId::kFontVariantEastAsian, CssValueId::kNormal,
     CssValue::Type::kValueList},
    {CssPropertyId::kFontKerning, CssValueId::kAuto, std::nullopt},
    {CssPropertyId::kFontOpticalSizing, CssValueId::kAuto, std::nullopt},
    {CssPropertyId::kFontVariationSettings, CssValueId::kNormal,
     CssValue::Type::kValueList},
    {CssPropertyId::kFontFeatureSettings, CssValueId::kNormal,
     CssValue::Type::kValueList},
    {CssPropertyId::kFontVariantAlternates, CssValueId::kNormal,
     CssValue::Type::kValueList},
    {CssPropertyId::kFontVariantPosition, CssValueId::kNormal, std::nullopt},
    {CssPropertyId::kFontVariantEmoji, CssValueId::kNormal, std::nullopt},
    // As in Blink, neither `ex-height 0.5` nor a calc() does.
    {CssPropertyId::kFontSizeAdjust, CssValueId::kNone,
     CssValue::Type::kNumericLiteral},
    {CssPropertyId::kFontLanguageOverride, CssValueId::kNormal,
     CssValue::Type::kString},
};

class StylePropertySerializer {
 public:
  StylePropertySerializer(const CssPropertyValueSet& set,
                          const bindings::RuntimeFeatureSet& features);

  std::u16string Declarations() const;
  std::optional<std::u16string> Shorthand(CssPropertyId id) const;

 private:
  using Longhands = base::span<const CssPropertyId>;

  // The declarations of a set with `all` as Blink's
  // CSSPropertyValueSetForSerializer walks them: `all` with those that it does
  // not set, if those that it sets all have its value, and else every property
  // in the place of `all`.
  static std::vector<CssPropertyValue> ResolveAll(
      const CssPropertyValueSet& set,
      const CssPropertyValue& all,
      const bindings::RuntimeFeatureSet& features);

  // The declaration that sets `longhand`, which may be `all`, or null.
  const CssPropertyValue* Find(CssPropertyId longhand) const;
  // The value of a longhand that a declaration sets.
  const CssValue& ValueOf(CssPropertyId longhand) const;

  // What can be said without looking at what the shorthand is: its text, which
  // is empty if its longhands do not go together, or nothing.
  std::optional<std::u16string> CommonChecks(
      const StylePropertyShorthand& shorthand) const;

  // The values of the longhands that are not `initial`, each with its text.
  std::u16string InOrder(Longhands longhands) const;
  std::u16string TwoValues(Longhands longhands) const;
  std::u16string FourValues(Longhands longhands) const;
  // The text that all the longhands have, or nothing.
  std::optional<std::u16string> CommonText(CssPropertyId shorthand) const;
  std::u16string BorderSide(Longhands longhands) const;
  std::optional<std::u16string> Border(CssPropertyId width,
                                       CssPropertyId style,
                                       CssPropertyId color) const;
  std::u16string BorderImage(Longhands longhands) const;
  std::u16string BorderRadius(Longhands longhands) const;
  std::u16string Columns() const;
  std::u16string ContainIntrinsicSize(Longhands longhands) const;
  std::optional<std::u16string> Font(Longhands longhands) const;
  // The shorthands that have a value for each layer, such as `background`.
  std::u16string Layers(CssPropertyId shorthand, Longhands longhands) const;
  std::u16string Marker() const;
  std::u16string Offset() const;
  std::u16string FontSynthesis() const;
  std::u16string FontVariant() const;
  std::optional<std::u16string> PageBreak(Longhands longhands) const;
  // The rules between columns or between rows.
  std::optional<std::u16string> GapRules(Longhands longhands) const;
  // The value that the rules of rows and of columns share, for `rule` and for
  // a shorthand of one longhand each.
  std::optional<std::u16string> Rule() const;
  std::optional<std::u16string> BothRules(Longhands longhands) const;
  // The insets of the rules in one direction: from a start to an end, of both
  // kinds of end at one side, and all four.
  std::u16string RuleInsetPair(Longhands longhands) const;
  std::optional<std::u16string> RuleInsetSide(Longhands longhands) const;
  std::u16string RuleInset(Longhands longhands) const;
  // Whether the first half of `longhands`, those of columns, has the values of
  // the second half.
  bool AreRulesAlike(Longhands longhands) const;
  std::u16string Container() const;
  // `scroll-timeline` and `view-timeline`.
  std::optional<std::u16string> Timelines(Longhands longhands) const;
  // The shorthands of where a range starts and where it ends.
  std::u16string Ranges(Longhands longhands) const;
  std::u16string FlexFlow(Longhands longhands) const;
  std::optional<std::u16string> Grid() const;
  std::u16string GridArea(Longhands longhands) const;
  std::u16string GridLine(Longhands longhands) const;
  std::u16string GridTemplate() const;
  std::u16string PositionTry() const;
  std::u16string TextBox() const;
  std::u16string TextDecoration(Longhands longhands) const;
  std::u16string TextWrap() const;
  std::u16string WhiteSpace() const;

  // Appends the value of a longhand of `font` or `font-variant` unless it is
  // `normal`. Returns false if those have no way to say it.
  bool AppendFontLonghand(CssPropertyId longhand, std::u16string& result) const;

  Longhands LonghandsOf(CssPropertyId shorthand) const {
    return ShorthandForProperty(shorthand, *features_).longhands;
  }

  const raw_ref<const bindings::RuntimeFeatureSet> features_;
  // The declaration of `all`, or null.
  const raw_ptr<const CssPropertyValue> all_;
  // Empty without `all`.
  const std::vector<CssPropertyValue> resolved_;
  const base::raw_span<const CssPropertyValue> declarations_;
};

const CssPropertyValue* FindAll(const CssPropertyValueSet& set) {
  const std::optional<size_t> index =
      set.HasAllProperty() ? set.FindPropertyIndex(CssPropertyId::kAll)
                           : std::nullopt;
  return index ? &set.Properties()[*index] : nullptr;
}

StylePropertySerializer::StylePropertySerializer(
    const CssPropertyValueSet& set,
    const bindings::RuntimeFeatureSet& features)
    : features_(features),
      all_(FindAll(set)),
      resolved_(all_ ? ResolveAll(set, *all_, features)
                     : std::vector<CssPropertyValue>()),
      declarations_(all_ ? base::span<const CssPropertyValue>(resolved_)
                         : set.Properties()) {}

// static
std::vector<CssPropertyValue> StylePropertySerializer::ResolveAll(
    const CssPropertyValueSet& set,
    const CssPropertyValue& all,
    const bindings::RuntimeFeatureSet& features) {
  const auto is_affected = [&](const CssPropertyValue& property) {
    return property.PropertyId() != CssPropertyId::kVariable &&
           CssProperty::Get(property.PropertyId()).IsAffectedByAll(features);
  };

  bool is_after_all = false;
  bool needs_expansion = false;
  PropertyIdSet set_after_all;
  for (const CssPropertyValue& property : set.Properties()) {
    if (property.PropertyId() == CssPropertyId::kAll) {
      is_after_all = true;
    } else if (is_after_all && is_affected(property) &&
               (property.IsImportant() || !all.IsImportant())) {
      set_after_all.set(IndexOf(property.PropertyId()));
      needs_expansion |= !(property.Value() == all.Value()) ||
                         property.IsImportant() != all.IsImportant();
    }
  }

  std::vector<CssPropertyValue> resolved;
  if (needs_expansion) {
    for (const CssProperty& property : CssPropertyTable()) {
      if (!IsCssPropertyAlias(property.id) && !property.IsShorthand() &&
          property.id != CssPropertyId::kAll &&
          property.IsAffectedByAll(features) &&
          !set_after_all.test(IndexOf(property.id))) {
        resolved.emplace_back(CssPropertyName(property.id), all.ValueRef(),
                              all.IsImportant());
      }
    }
  }
  for (const CssPropertyValue& property : set.Properties()) {
    const bool is_there =
        property.PropertyId() == CssPropertyId::kAll ? !needs_expansion
        : is_affected(property)
            ? needs_expansion &&
                  set_after_all.test(IndexOf(property.PropertyId()))
            : true;
    if (is_there) {
      resolved.push_back(property);
    }
  }
  return resolved;
}

const CssPropertyValue* StylePropertySerializer::Find(
    CssPropertyId longhand) const {
  const auto found =
      std::ranges::find(declarations_, longhand, &CssPropertyValue::PropertyId);
  return found == declarations_.end() ? all_.get() : &*found;
}

const CssValue& StylePropertySerializer::ValueOf(CssPropertyId longhand) const {
  const CssPropertyValue* const declaration = Find(longhand);
  CHECK(declaration);
  return declaration->Value();
}

std::u16string StylePropertySerializer::Declarations() const {
  std::u16string result;
  const auto append = [&](std::u16string_view name, std::u16string_view value,
                          bool important) {
    if (!result.empty()) {
      result += u' ';
    }
    result += name;
    result += u": ";
    result += value;
    if (important) {
      result += u" !important";
    }
    result += u';';
  };

  PropertyIdSet written;
  PropertyIdSet tried;
  for (const CssPropertyValue& declaration : declarations_) {
    const CssPropertyId id = declaration.PropertyId();
    if (id == CssPropertyId::kVariable) {
      std::u16string name;
      // As in Blink, which checks an identifier's start only in the first
      // declaration. The names start with two dashes, which need no escape.
      SerializeIdentifier(declaration.name().ToString(), name,
                          /*skip_start_checks=*/!result.empty());
      append(name, declaration.Value().CssText(), declaration.IsImportant());
      continue;
    }
    if (id != CssPropertyId::kAll) {
      if (written.test(IndexOf(id))) {
        continue;
      }
      bool is_in_shorthand = false;
      for (const StylePropertyShorthand& shorthand :
           MatchingShorthandsForLonghand(id, *features_)) {
        // A shorthand of one longhand is an alias that a shorthand stands for.
        if (shorthand.longhands.size() == 1 ||
            tried.test(IndexOf(shorthand.id))) {
          continue;
        }
        tried.set(IndexOf(shorthand.id));
        if (std::ranges::any_of(shorthand.longhands, [&](CssPropertyId other) {
              return written.test(IndexOf(other));
            })) {
          continue;
        }
        const std::optional<std::u16string> value = Shorthand(shorthand.id);
        if (!value || value->empty()) {
          continue;
        }
        append(CssPropertyName(shorthand.id).ToString(), *value,
               declaration.IsImportant());
        for (CssPropertyId longhand : shorthand.longhands) {
          written.set(IndexOf(longhand));
        }
        is_in_shorthand = true;
        break;
      }
      if (is_in_shorthand) {
        continue;
      }
    }
    append(declaration.name().ToString(), declaration.Value().CssText(),
           declaration.IsImportant());
  }
  return result;
}

std::optional<std::u16string> StylePropertySerializer::CommonChecks(
    const StylePropertyShorthand& shorthand) const {
  CHECK(!shorthand.longhands.empty());
  std::vector<const CssPropertyValue*> declarations;
  for (CssPropertyId longhand : shorthand.longhands) {
    const CssPropertyValue* const declaration = Find(longhand);
    if (!declaration ||
        (!declarations.empty() &&
         declaration->IsImportant() != declarations.front()->IsImportant())) {
      return u"";
    }
    declarations.push_back(declaration);
  }

  const CssValue& first = declarations.front()->Value();
  const auto* const substitution =
      DynamicTo<CssPendingSubstitutionValue>(&first);
  if ((first.IsCssWideKeyword() || substitution) &&
      std::ranges::all_of(declarations, [&](const CssPropertyValue* other) {
        return other->Value() == first;
      })) {
    if (!substitution) {
      return first.CssText();
    }
    return substitution->ShorthandPropertyId() == shorthand.id
               ? substitution->ShorthandValue().CssText()
               : u"";
  }

  const bool allows_initial = AllowsInitial(shorthand.id);
  for (const CssPropertyValue* declaration : declarations) {
    const CssValue& value = declaration->Value();
    if ((value.IsCssWideKeyword() && !(allows_initial && IsInitial(value))) ||
        IsA<CssPendingSubstitutionValue>(value) ||
        IsA<CssUnparsedDeclarationValue>(value)) {
      return u"";
    }
  }
  return std::nullopt;
}

std::optional<std::u16string> StylePropertySerializer::Shorthand(
    CssPropertyId id) const {
  const StylePropertyShorthand shorthand = ShorthandForProperty(id, *features_);
  std::optional<std::u16string> common = CommonChecks(shorthand);
  if (common) {
    return common;
  }

  const Longhands longhands = shorthand.longhands;
  switch (id) {
    case CssPropertyId::kBorder:
      return Border(CssPropertyId::kBorderWidth, CssPropertyId::kBorderStyle,
                    CssPropertyId::kBorderColor);
    case CssPropertyId::kBorderBlock:
      return Border(CssPropertyId::kBorderBlockWidth,
                    CssPropertyId::kBorderBlockStyle,
                    CssPropertyId::kBorderBlockColor);
    case CssPropertyId::kBorderInline:
      return Border(CssPropertyId::kBorderInlineWidth,
                    CssPropertyId::kBorderInlineStyle,
                    CssPropertyId::kBorderInlineColor);
    case CssPropertyId::kBorderBottom:
    case CssPropertyId::kBorderLeft:
    case CssPropertyId::kBorderRight:
    case CssPropertyId::kBorderTop:
      return BorderSide(longhands);
    case CssPropertyId::kBorderImage:
      return BorderImage(longhands);
    case CssPropertyId::kBorderRadius:
      return BorderRadius(longhands);
    case CssPropertyId::kContainIntrinsicSize:
      return ContainIntrinsicSize(longhands);
    case CssPropertyId::kFont:
      return Font(longhands);
    case CssPropertyId::kFontSynthesis:
      return FontSynthesis();
    case CssPropertyId::kFontVariant:
      return FontVariant();
    case CssPropertyId::kTextBox:
      return TextBox();
    case CssPropertyId::kTextDecoration:
      return TextDecoration(longhands);
    case CssPropertyId::kTextWrap:
      return TextWrap();
    case CssPropertyId::kWhiteSpace:
      return WhiteSpace();
    case CssPropertyId::kColumns:
      return Columns();
    case CssPropertyId::kPageBreakAfter:
    case CssPropertyId::kPageBreakBefore:
    case CssPropertyId::kPageBreakInside:
      return PageBreak(longhands);
    case CssPropertyId::kColumnRule:
    case CssPropertyId::kRowRule:
      return GapRules(longhands);
    case CssPropertyId::kRule:
      return Rule();
    case CssPropertyId::kRuleBreak:
    case CssPropertyId::kRuleColor:
    case CssPropertyId::kRuleStyle:
    case CssPropertyId::kRuleVisibilityItems:
    case CssPropertyId::kRuleWidth:
      return BothRules(longhands);
    case CssPropertyId::kColumnRuleInsetCap:
    case CssPropertyId::kColumnRuleInsetJunction:
    case CssPropertyId::kRowRuleInsetCap:
    case CssPropertyId::kRowRuleInsetJunction:
      return RuleInsetPair(longhands);
    case CssPropertyId::kColumnRuleInsetEnd:
    case CssPropertyId::kColumnRuleInsetStart:
    case CssPropertyId::kRowRuleInsetEnd:
    case CssPropertyId::kRowRuleInsetStart:
      return RuleInsetSide(longhands);
    case CssPropertyId::kColumnRuleInset:
    case CssPropertyId::kRowRuleInset:
      return RuleInset(longhands);
    case CssPropertyId::kRuleInsetCap:
    case CssPropertyId::kRuleInsetJunction:
      return AreRulesAlike(longhands)
                 ? std::optional(RuleInsetPair(longhands.first(2u)))
                 : std::nullopt;
    case CssPropertyId::kRuleInsetEnd:
    case CssPropertyId::kRuleInsetStart: {
      const CssValue& value = ValueOf(longhands.front());
      return std::ranges::all_of(longhands,
                                 [&](CssPropertyId longhand) {
                                   return ValueOf(longhand) == value;
                                 })
                 ? std::optional(value.CssText())
                 : std::nullopt;
    }
    case CssPropertyId::kRuleInset:
      return AreRulesAlike(longhands)
                 ? std::optional(RuleInset(longhands.first(4u)))
                 : std::nullopt;
    case CssPropertyId::kContainer:
      return Container();
    case CssPropertyId::kScrollTimeline:
    case CssPropertyId::kViewTimeline:
      return Timelines(longhands);
    case CssPropertyId::kAnimationRange:
    case CssPropertyId::kTimelineTriggerActivationRange:
    case CssPropertyId::kTimelineTriggerActiveRange:
      return Ranges(longhands);
    case CssPropertyId::kFlexFlow:
      return FlexFlow(longhands);
    case CssPropertyId::kGrid:
      return Grid();
    case CssPropertyId::kGridArea:
      return GridArea(longhands);
    case CssPropertyId::kGridColumn:
    case CssPropertyId::kGridRow:
      return GridLine(longhands);
    case CssPropertyId::kGridTemplate:
      return GridTemplate();
    case CssPropertyId::kPositionTry:
      return PositionTry();
    case CssPropertyId::kAnimation:
    case CssPropertyId::kBackground:
    case CssPropertyId::kBackgroundPosition:
    case CssPropertyId::kMask:
    case CssPropertyId::kMaskPosition:
    case CssPropertyId::kTimelineTrigger:
    case CssPropertyId::kTransition:
      return Layers(shorthand.id, longhands);
    case CssPropertyId::kMarker:
      return Marker();
    case CssPropertyId::kOffset:
      return Offset();
    case CssPropertyId::kBorderBlockEnd:
    case CssPropertyId::kBorderBlockStart:
    case CssPropertyId::kBorderInlineEnd:
    case CssPropertyId::kBorderInlineStart:
    case CssPropertyId::kFlex:
    case CssPropertyId::kListStyle:
    case CssPropertyId::kOutline:
    case CssPropertyId::kTextEmphasis:
    case CssPropertyId::kWebkitTextStroke:
      return InOrder(longhands);
    case CssPropertyId::kBorderColor:
    case CssPropertyId::kBorderStyle:
    case CssPropertyId::kBorderWidth:
    case CssPropertyId::kCornerShape:
    case CssPropertyId::kInset:
    case CssPropertyId::kMargin:
    case CssPropertyId::kPadding:
    case CssPropertyId::kScrollMargin:
    case CssPropertyId::kScrollPadding:
      return FourValues(longhands);
    case CssPropertyId::kBorderBlockColor:
    case CssPropertyId::kBorderBlockStyle:
    case CssPropertyId::kBorderBlockWidth:
    case CssPropertyId::kBorderInlineColor:
    case CssPropertyId::kBorderInlineStyle:
    case CssPropertyId::kBorderInlineWidth:
    case CssPropertyId::kBorderSpacing:
    case CssPropertyId::kCornerBlockEndShape:
    case CssPropertyId::kCornerBlockStartShape:
    case CssPropertyId::kCornerBottomShape:
    case CssPropertyId::kCornerInlineEndShape:
    case CssPropertyId::kCornerInlineStartShape:
    case CssPropertyId::kCornerLeftShape:
    case CssPropertyId::kCornerRightShape:
    case CssPropertyId::kCornerTopShape:
    case CssPropertyId::kGap:
    case CssPropertyId::kInsetBlock:
    case CssPropertyId::kInsetInline:
    case CssPropertyId::kInterestDelay:
    case CssPropertyId::kMarginBlock:
    case CssPropertyId::kMarginInline:
    case CssPropertyId::kOverflow:
    case CssPropertyId::kOverscrollBehavior:
    case CssPropertyId::kPaddingBlock:
    case CssPropertyId::kPaddingInline:
    case CssPropertyId::kPlaceContent:
    case CssPropertyId::kPlaceItems:
    case CssPropertyId::kPlaceSelf:
    case CssPropertyId::kScrollMarginBlock:
    case CssPropertyId::kScrollMarginInline:
    case CssPropertyId::kScrollPaddingBlock:
    case CssPropertyId::kScrollPaddingInline:
      return TwoValues(longhands);
    default:
      // A longhand of it that has to have a value has none here yet, or Blink
      // writes none for it, as for -webkit-column-break-before.
      return std::nullopt;
  }
}

std::u16string StylePropertySerializer::InOrder(Longhands longhands) const {
  std::u16string result;
  for (CssPropertyId longhand : longhands) {
    const CssValue& value = ValueOf(longhand);
    if (!IsInitial(value)) {
      AppendWithSpace(value.CssText(), result);
    }
  }
  return result;
}

std::u16string StylePropertySerializer::TwoValues(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 2u);
  const CssValue& start = ValueOf(longhands[0]);
  const CssValue& end = ValueOf(longhands[1]);
  std::u16string result = start.CssText();
  if (!(start == end)) {
    result += u' ' + end.CssText();
  }
  return result;
}

std::u16string StylePropertySerializer::FourValues(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 4u);
  return SerializeFourValues(ValueOf(longhands[0]), ValueOf(longhands[1]),
                             ValueOf(longhands[2]), ValueOf(longhands[3]));
}

std::optional<std::u16string> StylePropertySerializer::CommonText(
    CssPropertyId shorthand) const {
  std::optional<std::u16string> common;
  for (CssPropertyId longhand : LonghandsOf(shorthand)) {
    std::u16string text = ValueOf(longhand).CssText();
    if (common && *common != text) {
      return std::nullopt;
    }
    common = std::move(text);
  }
  return common;
}

std::u16string StylePropertySerializer::Marker() const {
  const CssValue& start = ValueOf(CssPropertyId::kMarkerStart);
  return start == ValueOf(CssPropertyId::kMarkerMid) &&
                 start == ValueOf(CssPropertyId::kMarkerEnd)
             ? start.CssText()
             : u"";
}

std::u16string StylePropertySerializer::BorderSide(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 3u);
  return SerializeBorderValues(ValueOf(longhands[0]).CssText(),
                               ValueOf(longhands[1]).CssText(),
                               ValueOf(longhands[2]).CssText());
}

std::optional<std::u16string> StylePropertySerializer::Border(
    CssPropertyId width,
    CssPropertyId style,
    CssPropertyId color) const {
  // `border` sets the image to its initial value, and cannot say another one.
  for (CssPropertyId longhand : LonghandsOf(CssPropertyId::kBorderImage)) {
    const CssPropertyValue* const image = Find(longhand);
    if (image && !IsInitial(image->Value()) &&
        !(image->Value() == *InitialCssValue(longhand))) {
      return std::nullopt;
    }
  }
  const std::optional<std::u16string> width_text = CommonText(width);
  const std::optional<std::u16string> style_text = CommonText(style);
  const std::optional<std::u16string> color_text = CommonText(color);
  if (!width_text || !style_text || !color_text) {
    return std::nullopt;
  }
  return SerializeBorderValues(*width_text, *style_text, *color_text);
}

std::u16string StylePropertySerializer::BorderImage(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 5u);
  const std::u16string source = ValueOf(longhands.front()).CssText();
  if (std::ranges::all_of(longhands.subspan(1u), [&](CssPropertyId longhand) {
        return ValueOf(longhand) == *InitialCssValue(longhand);
      })) {
    return source;
  }
  return base::StrCat({source, u" ", ValueOf(longhands[1]).CssText(), u" / ",
                       ValueOf(longhands[2]).CssText(), u" / ",
                       ValueOf(longhands[3]).CssText(), u" ",
                       ValueOf(longhands[4]).CssText()});
}

std::u16string StylePropertySerializer::BorderRadius(
    Longhands longhands) const {
  CHECK_EQ(longhands.size(), 4u);
  const auto& top_left = To<CssValuePair>(ValueOf(longhands[0]));
  const auto& top_right = To<CssValuePair>(ValueOf(longhands[1]));
  const auto& bottom_right = To<CssValuePair>(ValueOf(longhands[2]));
  const auto& bottom_left = To<CssValuePair>(ValueOf(longhands[3]));
  std::u16string result =
      SerializeFourValues(top_left.First(), top_right.First(),
                          bottom_right.First(), bottom_left.First());
  if (std::ranges::any_of(longhands, [&](CssPropertyId longhand) {
        const auto& radius = To<CssValuePair>(ValueOf(longhand));
        return !(radius.First() == radius.Second());
      })) {
    result += u" / " +
              SerializeFourValues(top_left.Second(), top_right.Second(),
                                  bottom_right.Second(), bottom_left.Second());
  }
  return result;
}

std::u16string StylePropertySerializer::Columns() const {
  const CssValue& width = ValueOf(CssPropertyId::kColumnWidth);
  const CssValue& count = ValueOf(CssPropertyId::kColumnCount);
  const CssValue& height = ValueOf(CssPropertyId::kColumnHeight);
  // As in Blink, `initial` is written, and column-wrap never is.
  std::u16string result;
  if (!IsKeyword(width, CssValueId::kAuto)) {
    AppendWithSpace(width.CssText(), result);
  }
  if (!IsKeyword(count, CssValueId::kAuto)) {
    AppendWithSpace(count.CssText(), result);
  }
  if (result.empty()) {
    result = u"auto";
  }
  if (!IsKeyword(height, CssValueId::kAuto)) {
    result += u" / " + height.CssText();
  }
  return result;
}

std::u16string StylePropertySerializer::ContainIntrinsicSize(
    Longhands longhands) const {
  std::optional<std::u16string> common =
      CommonText(CssPropertyId::kContainIntrinsicSize);
  return common ? *std::move(common) : InOrder(longhands);
}

bool StylePropertySerializer::AppendFontLonghand(CssPropertyId longhand,
                                                 std::u16string& result) const {
  const CssValue& value = ValueOf(longhand);
  std::u16string text;
  if (longhand == CssPropertyId::kFontStretch) {
    const std::optional<CssValueId> keyword = FontStretchKeyword(value);
    if (!keyword) {
      return false;
    }
    text = *keyword == CssValueId::kNormal ? u"" : NameOf(*keyword);
  } else if (!IsKeyword(value, CssValueId::kNormal)) {
    text = value.CssText();
  }
  // A value from a system font has no text.
  if (text.empty()) {
    return true;
  }
  if (!result.empty()) {
    result += longhand == CssPropertyId::kLineHeight ? u" / " : u" ";
  }
  result += text;
  return true;
}

std::optional<std::u16string> StylePropertySerializer::Font(
    Longhands longhands) const {
  for (const FontReset& reset : kFontResets) {
    // Null if the feature of the property is off.
    const CssPropertyValue* const declaration = Find(reset.id);
    if (!declaration) {
      continue;
    }
    const CssValue& value = declaration->Value();
    if ((IsA<CssIdentifierValue>(value) && !IsKeyword(value, reset.initial)) ||
        value.type() == reset.other) {
      return u"";
    }
  }

  const CssValue& first = ValueOf(longhands.front());
  if (const auto* const system_font =
          DynamicTo<CssPendingSystemFontValue>(&first)) {
    return std::ranges::all_of(longhands,
                               [&](CssPropertyId longhand) {
                                 return ValueOf(longhand) == first;
                               })
               ? NameOf(system_font->SystemFontId())
               : u"";
  }
  if (std::ranges::any_of(longhands, [&](CssPropertyId longhand) {
        return IsA<CssPendingSystemFontValue>(ValueOf(longhand));
      })) {
    return u"";
  }

  const CssValue& caps = ValueOf(CssPropertyId::kFontVariantCaps);
  if (IsA<CssIdentifierValue>(caps) &&
      !IsKeyword(caps, CssValueId::kSmallCaps) &&
      !IsKeyword(caps, CssValueId::kNormal)) {
    return u"";
  }
  std::u16string result;
  AppendFontLonghand(CssPropertyId::kFontStyle, result);
  AppendFontLonghand(CssPropertyId::kFontVariantCaps, result);
  AppendFontLonghand(CssPropertyId::kFontWeight, result);
  if (!AppendFontLonghand(CssPropertyId::kFontStretch, result)) {
    return std::nullopt;
  }
  AppendWithSpace(ValueOf(CssPropertyId::kFontSize).CssText(), result);
  AppendFontLonghand(CssPropertyId::kLineHeight, result);
  AppendWithSpace(ValueOf(CssPropertyId::kFontFamily).CssText(), result);
  return result;
}

std::u16string StylePropertySerializer::FontVariant() const {
  std::u16string result;
  AppendFontLonghand(CssPropertyId::kFontVariantLigatures, result);
  const bool has_no_ligatures = result == u"none";
  for (CssPropertyId longhand :
       {CssPropertyId::kFontVariantCaps, CssPropertyId::kFontVariantAlternates,
        CssPropertyId::kFontVariantNumeric,
        CssPropertyId::kFontVariantEastAsian,
        CssPropertyId::kFontVariantPosition,
        CssPropertyId::kFontVariantEmoji}) {
    AppendFontLonghand(longhand, result);
  }
  // `font-variant: none` takes nothing beside it.
  if (has_no_ligatures && result != u"none") {
    return u"";
  }
  return result.empty() ? u"normal" : result;
}

std::u16string StylePropertySerializer::FontSynthesis() const {
  std::u16string result;
  if (IsKeyword(ValueOf(CssPropertyId::kFontSynthesisWeight),
                CssValueId::kAuto)) {
    AppendWithSpace(u"weight", result);
  }
  if (IsKeyword(ValueOf(CssPropertyId::kFontSynthesisStyle),
                CssValueId::kAuto)) {
    AppendWithSpace(u"style", result);
  }
  if (IsKeyword(ValueOf(CssPropertyId::kFontSynthesisSmallCaps),
                CssValueId::kAuto)) {
    AppendWithSpace(u"small-caps", result);
  }
  return result.empty() ? u"none" : result;
}

std::u16string StylePropertySerializer::Layers(CssPropertyId shorthand,
                                               Longhands longhands) const {
  const auto list_of = [](const CssValue& value) {
    return value.type() == CssValue::Type::kValueList ? &To<CssValueList>(value)
                                                      : nullptr;
  };
  std::vector<std::reference_wrapper<const CssValue>> values;
  size_t layers = 1;
  std::optional<size_t> first_size;
  for (CssPropertyId longhand : longhands) {
    const CssValue& value = values.emplace_back(ValueOf(longhand));
    if (const CssValueList* const list = list_of(value)) {
      // Of the shorthands, Blink asks only this one for lists of one length.
      if (shorthand == CssPropertyId::kTimelineTrigger &&
          first_size.value_or(list->size()) != list->size()) {
        return u"";
      }
      first_size = list->size();
      layers = std::max(layers, list->size());
    }
  }

  std::u16string result;
  for (size_t layer = 0; layer < layers; ++layer) {
    // The value that the longhand at `index` has for the layer, or null.
    const auto value_at = [&](size_t index) -> const CssValue* {
      const CssValue& value = values[index];
      if (const CssValueList* const list = list_of(value)) {
        return layer < list->size() ? &list->Item(layer) : nullptr;
      }
      // A color is of the last layer, and a value alone of the first.
      const size_t own_layer =
          longhands[index] == CssPropertyId::kBackgroundColor ? layers - 1 : 0;
      return layer == own_layer ? &value : nullptr;
    };
    std::u16string text;
    bool has_position = false;
    CssValueId mask_origin = CssValueId::kBorderBox;
    for (size_t i = 0; i < longhands.size(); ++i) {
      const CssPropertyId longhand = longhands[i];
      const CssValue* const value = value_at(i);
      if (!value) {
        continue;
      }
      if (shorthand == CssPropertyId::kMask) {
        const auto* const keyword = DynamicTo<CssIdentifierValue>(value);
        if (longhand == CssPropertyId::kMaskOrigin) {
          // It goes with mask-clip.
          if (keyword) {
            mask_origin = keyword->value_id();
          }
          continue;
        }
        if (longhand == CssPropertyId::kMaskClip) {
          AppendMaskBoxes(
              mask_origin,
              keyword ? keyword->value_id() : CssValueId::kBorderBox, text);
          continue;
        }
        if (longhand == CssPropertyId::kWebkitMaskPositionX) {
          continue;
        }
        if (longhand == CssPropertyId::kWebkitMaskPositionY) {
          CHECK_EQ(longhands[i - 1], CssPropertyId::kWebkitMaskPositionX);
          const CssValue* const x = value_at(i - 1);
          if (x && (!IsZeroPercent(*x) || !IsZeroPercent(*value))) {
            has_position = true;
            AppendWithSpace(x->CssText() + u' ' + value->CssText(), text);
          }
          continue;
        }
        if (IsImpliedByMask(longhand, *value)) {
          continue;
        }
      }
      if (shorthand == CssPropertyId::kAnimation &&
          IsResetByAnimation(longhand)) {
        const CssValueId initial = longhand == CssPropertyId::kAnimationTimeline
                                       ? CssValueId::kAuto
                                       : CssValueId::kNormal;
        if (layer > 0 || !IsKeyword(*value, initial)) {
          return u"";
        }
        continue;
      }
      if (IsInitial(*value) ||
          (shorthand == CssPropertyId::kTransition &&
           IsImpliedByTransition(longhand, *value)) ||
          (shorthand == CssPropertyId::kTimelineTrigger &&
           IsImpliedByTimelineTrigger(longhand, *value,
                                      i > 0 ? value_at(i - 1) : nullptr))) {
        continue;
      }
      if (longhand == CssPropertyId::kTimelineTriggerActiveRangeStart) {
        text += u" / " + value->CssText();
        continue;
      }
      if (longhand == CssPropertyId::kBackgroundSize ||
          longhand == CssPropertyId::kMaskSize) {
        // A size has to have a position before it.
        text += has_position ? u" / " : u" 0% 0% / ";
        text += value->CssText();
        continue;
      }
      AppendWithSpace(value->CssText(), text);
      has_position |= longhand == CssPropertyId::kBackgroundPositionX ||
                      longhand == CssPropertyId::kBackgroundPositionY;
    }
    if (text.empty()) {
      if (shorthand == CssPropertyId::kMask ||
          shorthand == CssPropertyId::kTimelineTrigger) {
        text = u"none";
      } else if (shorthand == CssPropertyId::kTransition) {
        text = u"all";
      }
    }
    if (!text.empty()) {
      if (!result.empty()) {
        result += u", ";
      }
      result += text;
    }
  }
  return result;
}

std::u16string StylePropertySerializer::Offset() const {
  const CssValue& position = ValueOf(CssPropertyId::kOffsetPosition);
  const CssValue& path = ValueOf(CssPropertyId::kOffsetPath);
  const CssValue& distance = ValueOf(CssPropertyId::kOffsetDistance);
  const CssValue& rotate = ValueOf(CssPropertyId::kOffsetRotate);
  const CssValue& anchor = ValueOf(CssPropertyId::kOffsetAnchor);

  const bool uses_distance = !IsZero(distance);
  const auto* const rotate_list = DynamicTo<CssValueList>(&rotate);
  const bool is_rotate_zero =
      rotate_list && rotate_list->size() == 1 && IsZero(rotate_list->Item(0));
  const bool is_rotate_auto =
      IsKeyword(rotate, CssValueId::kAuto) ||
      (rotate_list && rotate_list->size() <= 2 &&
       IsKeyword(rotate_list->Item(0), CssValueId::kAuto) &&
       (rotate_list->size() == 1 || IsZero(rotate_list->Item(1))));
  const bool uses_rotate = (uses_distance && is_rotate_zero) || !is_rotate_auto;
  const bool uses_path =
      uses_rotate || uses_distance || !IsKeyword(path, CssValueId::kNone);

  std::u16string result;
  if (!uses_path || !IsKeyword(position, CssValueId::kNormal)) {
    result = position.CssText();
  }
  if (uses_path) {
    AppendWithSpace(path.CssText(), result);
  }
  if (uses_distance) {
    AppendWithSpace(distance.CssText(), result);
  }
  if (uses_rotate) {
    AppendWithSpace(rotate.CssText(), result);
  }
  if (!IsKeyword(anchor, CssValueId::kAuto)) {
    result += u" / " + anchor.CssText();
  }
  return result;
}

// https://drafts.csswg.org/css-break/#page-break-properties
std::optional<std::u16string> StylePropertySerializer::PageBreak(
    Longhands longhands) const {
  CHECK_EQ(longhands.size(), 1u);
  const CssValue& value = ValueOf(longhands[0]);
  if (IsKeyword(value, CssValueId::kPage)) {
    return u"always";
  }
  for (const CssValueId keyword : {CssValueId::kAuto, CssValueId::kAvoid,
                                   CssValueId::kLeft, CssValueId::kRight}) {
    if (IsKeyword(value, keyword)) {
      return NameOf(keyword);
    }
  }
  return std::nullopt;
}

// https://drafts.csswg.org/css-gaps-1/#rule-bi-directional
std::optional<std::u16string> StylePropertySerializer::BothRules(
    Longhands longhands) const {
  CHECK_EQ(longhands.size(), 2u);
  const CssValue& value = ValueOf(longhands[0]);
  if (!(value == ValueOf(longhands[1]))) {
    return std::nullopt;
  }
  return value.CssText();
}

std::optional<std::u16string> StylePropertySerializer::GapRules(
    Longhands longhands) const {
  CHECK_EQ(longhands.size(), 3u);
  const std::vector<const CssValue*> widths = GapValues(ValueOf(longhands[0]));
  const std::vector<const CssValue*> styles = GapValues(ValueOf(longhands[1]));
  const std::vector<const CssValue*> colors = GapValues(ValueOf(longhands[2]));
  if (styles.size() != widths.size() || colors.size() != widths.size()) {
    return std::nullopt;
  }
  std::u16string result;
  for (size_t i = 0; i < widths.size(); ++i) {
    const auto* const width = DynamicTo<CssRepeatValue>(widths[i]);
    const auto* const style = DynamicTo<CssRepeatValue>(styles[i]);
    const auto* const color = DynamicTo<CssRepeatValue>(colors[i]);
    std::optional<std::u16string> rule;
    if (width && style && color) {
      rule = SerializeRepeatedGapRules(*width, *style, *color);
    } else if (!width && !style && !color) {
      rule = SerializeGapRule(*widths[i], *styles[i], *colors[i]);
    }
    if (!rule) {
      return std::nullopt;
    }
    if (i > 0) {
      result += u", ";
    }
    result += *rule;
  }
  return result;
}

std::optional<std::u16string> StylePropertySerializer::Rule() const {
  const Longhands columns = LonghandsOf(CssPropertyId::kColumnRule);
  const Longhands rows = LonghandsOf(CssPropertyId::kRowRule);
  CHECK_EQ(columns.size(), rows.size());
  for (size_t i = 0; i < columns.size(); ++i) {
    if (!(ValueOf(columns[i]) == ValueOf(rows[i]))) {
      return std::nullopt;
    }
  }
  return GapRules(columns);
}

// As in Blink, two equal ends are written as one only if they are one value,
// so that `0px` is written once and `1em` twice.
std::u16string StylePropertySerializer::RuleInsetPair(
    Longhands longhands) const {
  CHECK_EQ(longhands.size(), 2u);
  const CssValue& start = ValueOf(longhands[0]);
  const CssValue& end = ValueOf(longhands[1]);
  std::u16string result = start.CssText();
  if (!AreOneCssValue(&start, &end)) {
    result += u' ' + end.CssText();
  }
  return result;
}

std::optional<std::u16string> StylePropertySerializer::RuleInsetSide(
    Longhands longhands) const {
  CHECK_EQ(longhands.size(), 2u);
  const CssValue& cap = ValueOf(longhands[0]);
  return AreOneCssValue(&cap, &ValueOf(longhands[1]))
             ? std::optional(cap.CssText())
             : std::nullopt;
}

std::u16string StylePropertySerializer::RuleInset(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 4u);
  const CssValue& cap_start = ValueOf(longhands[0]);
  if (std::ranges::all_of(longhands, [&](CssPropertyId longhand) {
        return ValueOf(longhand) == cap_start;
      })) {
    return cap_start.CssText();
  }
  return base::StrCat(
      {cap_start.CssText(), u" ", ValueOf(longhands[1]).CssText(), u" / ",
       ValueOf(longhands[2]).CssText(), u" ", ValueOf(longhands[3]).CssText()});
}

bool StylePropertySerializer::AreRulesAlike(Longhands longhands) const {
  return std::ranges::equal(longhands.first(longhands.size() / 2),
                            longhands.subspan(longhands.size() / 2),
                            [&](CssPropertyId column, CssPropertyId row) {
                              return ValueOf(column) == ValueOf(row);
                            });
}

std::u16string StylePropertySerializer::Container() const {
  std::u16string result = ValueOf(CssPropertyId::kContainerName).CssText();
  const CssValue& type = ValueOf(CssPropertyId::kContainerType);
  if (!IsKeyword(type, CssValueId::kNormal)) {
    result += u" / " + type.CssText();
  }
  return result;
}

std::optional<std::u16string> StylePropertySerializer::Timelines(
    Longhands longhands) const {
  const auto& names = To<CssValueList>(ValueOf(longhands[0]));
  const auto& axes = To<CssValueList>(ValueOf(longhands[1]));
  const CssValueList* const insets =
      longhands.size() > 2 ? &To<CssValueList>(ValueOf(longhands[2])) : nullptr;
  const auto is_auto_pair = [](const CssValue& value) {
    const auto* const pair = DynamicTo<CssValuePair>(&value);
    return pair && IsKeyword(pair->First(), CssValueId::kAuto) &&
           IsKeyword(pair->Second(), CssValueId::kAuto);
  };
  const bool is_axis_initial =
      axes.size() == 1 && IsKeyword(axes.First(), CssValueId::kBlock);
  const bool is_inset_initial =
      !insets || (insets->size() == 1 && is_auto_pair(insets->First()));
  if ((!is_axis_initial && axes.size() != names.size()) ||
      (!is_inset_initial && insets->size() != names.size())) {
    return std::nullopt;
  }

  std::u16string result;
  for (size_t i = 0; i < names.size(); ++i) {
    if (i > 0) {
      result += u", ";
    }
    // The name is always there, as `none inline` is not `inline`.
    result += names.Item(i).CssText();
    if (!is_axis_initial && !IsKeyword(axes.Item(i), CssValueId::kBlock)) {
      result += u' ' + axes.Item(i).CssText();
    }
    if (!is_inset_initial && !is_auto_pair(insets->Item(i))) {
      result += u' ' + insets->Item(i).CssText();
    }
  }
  return result;
}

std::u16string StylePropertySerializer::Ranges(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 2u);
  const auto& starts = To<CssValueList>(ValueOf(longhands[0]));
  const auto& ends = To<CssValueList>(ValueOf(longhands[1]));
  if (starts.size() != ends.size()) {
    return u"";
  }
  std::u16string result;
  for (size_t i = 0; i < starts.size(); ++i) {
    if (i > 0) {
      result += u", ";
    }
    const CssValue& end = ends.Item(i);
    result += starts.Item(i).CssText();
    // An active range ends at `auto` if nothing is said, and at no point that
    // `normal` could stand for.
    const bool is_implied =
        longhands[1] == CssPropertyId::kTimelineTriggerActiveRangeEnd &&
                IsA<CssIdentifierValue>(end)
            ? IsKeyword(end, CssValueId::kAuto)
            : IsImpliedRangeEnd(starts.Item(i), end);
    if (!is_implied) {
      result += u' ' + end.CssText();
    }
  }
  return result;
}

std::u16string StylePropertySerializer::FlexFlow(Longhands longhands) const {
  std::u16string result;
  for (CssPropertyId longhand : longhands) {
    const CssValue& value = ValueOf(longhand);
    if (!(value == *InitialCssValue(longhand))) {
      AppendWithSpace(value.CssText(), result);
    }
  }
  return result.empty() ? InitialCssValue(longhands.front())->CssText()
                        : result;
}

std::optional<std::u16string> StylePropertySerializer::Grid() const {
  const CssValue& rows = ValueOf(CssPropertyId::kGridTemplateRows);
  const CssValue& columns = ValueOf(CssPropertyId::kGridTemplateColumns);
  const CssValue& auto_rows = ValueOf(CssPropertyId::kGridAutoRows);
  const CssValue& auto_columns = ValueOf(CssPropertyId::kGridAutoColumns);
  // These three have a list only if they were set on their own.
  const auto* const flow =
      DynamicTo<CssValueList>(&ValueOf(CssPropertyId::kGridAutoFlow));
  if ((flow || IsA<CssValueList>(auto_rows) ||
       IsA<CssValueList>(auto_columns)) &&
      !IsKeyword(ValueOf(CssPropertyId::kGridTemplateAreas),
                 CssValueId::kNone)) {
    return std::nullopt;
  }

  const CssValueList* const row_tracks = GridAutoTracks(auto_rows);
  const CssValueList* const column_tracks = GridAutoTracks(auto_columns);
  const bool has_rows = !IsKeyword(rows, CssValueId::kNone);
  const bool has_columns = !IsKeyword(columns, CssValueId::kNone);
  if ((has_rows && row_tracks) || (has_columns && column_tracks) ||
      (row_tracks && column_tracks)) {
    return std::nullopt;
  }
  if (!flow ||
      (flow->size() == 1 && IsKeyword(flow->First(), CssValueId::kRow) &&
       !row_tracks && !column_tracks)) {
    return GridTemplate();
  }
  if (has_rows && has_columns) {
    return std::nullopt;
  }

  std::u16string auto_flow = u"auto-flow";
  if (HasKeyword(*flow, CssValueId::kDense)) {
    auto_flow += u" dense";
  }
  if (HasKeyword(*flow, CssValueId::kColumn)) {
    if (column_tracks) {
      auto_flow += u' ' + column_tracks->CssText();
    }
    return rows.CssText() + u" / " + auto_flow;
  }
  if (row_tracks) {
    auto_flow += u' ' + row_tracks->CssText();
  }
  return auto_flow + u" / " + columns.CssText();
}

std::u16string StylePropertySerializer::GridArea(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 4u);
  const CssValue& row_start = ValueOf(longhands[0]);
  const CssValue& column_start = ValueOf(longhands[1]);
  const CssValue& row_end = ValueOf(longhands[2]);
  const CssValue& column_end = ValueOf(longhands[3]);

  const bool has_column_end = NeedsGridLineEnd(column_start, column_end);
  const bool has_row_end =
      has_column_end || NeedsGridLineEnd(row_start, row_end);
  const bool has_column_start =
      has_row_end || NeedsGridLineEnd(row_start, column_start);
  std::u16string result = row_start.CssText();
  if (has_column_start) {
    result += u" / " + column_start.CssText();
  }
  if (has_row_end) {
    result += u" / " + row_end.CssText();
  }
  if (has_column_end) {
    result += u" / " + column_end.CssText();
  }
  return result;
}

std::u16string StylePropertySerializer::GridLine(Longhands longhands) const {
  CHECK_EQ(longhands.size(), 2u);
  const CssValue& start = ValueOf(longhands[0]);
  const CssValue& end = ValueOf(longhands[1]);
  std::u16string result = start.CssText();
  if (NeedsGridLineEnd(start, end)) {
    result += u" / " + end.CssText();
  }
  return result;
}

std::u16string StylePropertySerializer::GridTemplate() const {
  const CssValue& rows = ValueOf(CssPropertyId::kGridTemplateRows);
  const CssValue& columns = ValueOf(CssPropertyId::kGridTemplateColumns);
  const bool has_rows = !IsKeyword(rows, CssValueId::kNone);
  const bool has_columns = !IsKeyword(columns, CssValueId::kNone);
  const auto* const areas = DynamicTo<CssGridTemplateAreasValue>(
      &ValueOf(CssPropertyId::kGridTemplateAreas));
  if (!areas) {
    return has_rows || has_columns ? rows.CssText() + u" / " + columns.CssText()
                                   : u"none";
  }
  // The shorthand sets the areas only beside their rows, and neither these nor
  // the columns may repeat there, as they line up with the strings.
  if (!has_rows || HasGridRepeat(rows) || HasGridRepeat(columns)) {
    return u"";
  }

  const auto& tracks = To<CssValueList>(rows);
  const auto num_rows = std::ranges::count_if(
      tracks, [](const scoped_refptr<const CssValue>& track) {
        return !IsA<CssGridLineNamesValue>(*track);
      });
  if (static_cast<size_t>(num_rows) != areas->RowCount()) {
    return u"";
  }
  const std::vector<std::u16string> row_texts = areas->RowTexts();
  std::u16string result;
  size_t row = 0;
  for (const scoped_refptr<const CssValue>& track : tracks) {
    if (IsA<CssGridLineNamesValue>(*track)) {
      AppendWithSpace(track->CssText(), result);
      continue;
    }
    std::u16string names;
    SerializeString(row_texts[row], names);
    AppendWithSpace(names, result);
    ++row;
    if (!IsKeyword(*track, CssValueId::kAuto)) {
      AppendWithSpace(track->CssText(), result);
    }
  }
  if (has_columns) {
    result += u" / " + columns.CssText();
  }
  return result;
}

std::u16string StylePropertySerializer::PositionTry() const {
  const CssValue& order = ValueOf(CssPropertyId::kPositionTryOrder);
  std::u16string result;
  if (!IsKeyword(order, CssValueId::kNormal)) {
    result = order.CssText();
  }
  AppendWithSpace(ValueOf(CssPropertyId::kPositionTryFallbacks).CssText(),
                  result);
  return result;
}

std::u16string StylePropertySerializer::TextBox() const {
  const CssValue& trim = ValueOf(CssPropertyId::kTextBoxTrim);
  const CssValue& edge = ValueOf(CssPropertyId::kTextBoxEdge);
  if (IsKeyword(edge, CssValueId::kAuto)) {
    return IsKeyword(trim, CssValueId::kNone) ? u"normal" : trim.CssText();
  }
  if (IsKeyword(trim, CssValueId::kTrimBoth)) {
    return edge.CssText();
  }
  return trim.CssText() + u' ' + edge.CssText();
}

std::u16string StylePropertySerializer::TextDecoration(
    Longhands longhands) const {
  const auto is_initial = [](CssPropertyId longhand, const CssValue& value) {
    switch (longhand) {
      case CssPropertyId::kTextDecorationColor:
        return IsKeyword(value, CssValueId::kCurrentcolor);
      case CssPropertyId::kTextDecorationLine:
        return IsKeyword(value, CssValueId::kNone);
      case CssPropertyId::kTextDecorationStyle:
        return IsKeyword(value, CssValueId::kSolid);
      case CssPropertyId::kTextDecorationThickness:
        return IsKeyword(value, CssValueId::kAuto);
      default:
        return false;
    }
  };
  std::u16string result;
  for (CssPropertyId longhand : longhands) {
    const CssValue& value = ValueOf(longhand);
    if (!IsInitial(value) && !is_initial(longhand, value)) {
      AppendWithSpace(value.CssText(), result);
    }
  }
  return result.empty() ? u"none" : result;
}

std::u16string StylePropertySerializer::TextWrap() const {
  const CssValueId mode =
      KeywordOf(ValueOf(CssPropertyId::kTextWrapMode), CssValueId::kWrap);
  const CssValueId style =
      KeywordOf(ValueOf(CssPropertyId::kTextWrapStyle), CssValueId::kAuto);
  if (style == CssValueId::kAuto) {
    return NameOf(mode);
  }
  if (mode == CssValueId::kWrap) {
    return NameOf(style);
  }
  return NameOf(mode) + u' ' + NameOf(style);
}

std::u16string StylePropertySerializer::WhiteSpace() const {
  const WhiteSpaceLonghands longhands(
      KeywordOf(ValueOf(CssPropertyId::kWhiteSpaceCollapse),
                CssValueId::kCollapse),
      KeywordOf(ValueOf(CssPropertyId::kTextWrapMode), CssValueId::kWrap));
  if (const std::optional<CssValueId> keyword =
          WhiteSpaceKeywordOf(longhands)) {
    return NameOf(*keyword);
  }
  std::u16string result;
  if (longhands.collapse != CssValueId::kCollapse) {
    AppendWithSpace(NameOf(longhands.collapse), result);
  }
  if (longhands.text_wrap_mode != CssValueId::kWrap) {
    AppendWithSpace(NameOf(longhands.text_wrap_mode), result);
  }
  return result;
}

}  // namespace

std::u16string SerializeDeclarations(
    const CssPropertyValueSet& declarations,
    const bindings::RuntimeFeatureSet& features) {
  return StylePropertySerializer(declarations, features).Declarations();
}

std::optional<std::u16string> SerializeShorthand(
    const CssPropertyValueSet& declarations,
    CssPropertyId shorthand,
    const bindings::RuntimeFeatureSet& features) {
  return StylePropertySerializer(declarations, features).Shorthand(shorthand);
}

}  // namespace mitto
