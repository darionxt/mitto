// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of columns, flexible boxes, containment, containers, anchors,
// breaks, scroll snapping, scrollbars and view transitions.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include <array>
#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_anchor_parsing.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_initial_value.h"
#include "mitto/css/css_layout_parsing.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_scoped_keyword_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"

namespace mitto {

namespace {

using bindings::RuntimeFeature;
using css_parsing_utils::AddProperty;
using css_parsing_utils::AtIdent;
using css_parsing_utils::ConsumeColumnCount;
using css_parsing_utils::ConsumeColumnLength;
using css_parsing_utils::ConsumeCommaSeparatedList;
using css_parsing_utils::ConsumeContainerName;
using css_parsing_utils::ConsumeCustomIdent;
using css_parsing_utils::ConsumeDashedIdent;
using css_parsing_utils::ConsumeGapLength;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::ConsumeLength;
using css_parsing_utils::ConsumeLengthOrPercent;
using css_parsing_utils::ConsumeNumber;
using css_parsing_utils::ConsumeSlashIncludingWhitespace;
using css_parsing_utils::IsImplicitProperty;

using Keyword = scoped_refptr<const CssIdentifierValue>;

Keyword MakeKeyword(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

bool IsKeyword(const Keyword& value, CssValueId id) {
  return value && value->value_id() == id;
}

// The values that are there, in order, or null if there is none.
scoped_refptr<const CssValue> SpaceSeparated(
    std::initializer_list<scoped_refptr<const CssValue>> values) {
  CssValueList::Values present;
  for (const scoped_refptr<const CssValue>& value : values) {
    if (value) {
      present.push_back(value);
    }
  }
  return present.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kSpace, std::move(present));
}

// Consumes `auto`, or a width or a count that is not there yet, and returns
// whether one was next.
bool ConsumeColumnWidthOrCount(CssTokenStream& stream,
                               const CssParserContext& context,
                               CssParserLocalContext& local_context,
                               scoped_refptr<const CssValue>& width,
                               scoped_refptr<const CssValue>& count) {
  if (ConsumeIdent<CssValueId::kAuto>(stream)) {
    return true;
  }
  if (!width) {
    width = ConsumeColumnLength(stream, context, local_context);
    if (width) {
      return true;
    }
  }
  if (!count) {
    count = ConsumeColumnCount(stream, context, local_context);
  }
  return count != nullptr;
}

// <'flex-basis'> as `flex` takes it too, where calc-size() goes by `keywords`.
scoped_refptr<const CssValue> ConsumeFlexBasis(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssCalcSizeKeywords keywords) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto, CssValueId::kContent,
                       CssValueId::kMinContent, CssValueId::kMaxContent,
                       CssValueId::kFitContent, CssValueId::kStretch>(stream)) {
    return keyword;
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kNonNegative,
                                css_parsing_utils::UnitlessQuirk::kForbid,
                                CssAnchorQueryTypes::kNone, keywords);
}

// The values of `flex`, of which those that it leaves out are null.
struct Flex {
  scoped_refptr<const CssPrimitiveValue> grow;
  scoped_refptr<const CssPrimitiveValue> shrink;
  scoped_refptr<const CssValue> basis;
};

// Consumes one of the values that are not there yet, and returns whether one
// was next.
bool ConsumeFlexValue(CssTokenStream& stream,
                      const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      Flex& flex) {
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  if (scoped_refptr<const CssPrimitiveValue> number = ConsumeNumber(
          stream, context, local_context, CssValueRange::kNonNegative)) {
    if (!flex.grow) {
      flex.grow = std::move(number);
      return true;
    }
    if (!flex.shrink) {
      flex.shrink = std::move(number);
      return true;
    }
    // A third number can only be the basis, for which zero needs no unit.
    const auto* literal = DynamicTo<CssNumericLiteralValue>(number.get());
    if (!flex.basis && literal && literal->ClampedDoubleValue() == 0) {
      flex.basis = CssNumericLiteralValue::Create(0, CssUnit::kPixels);
      return true;
    }
    stream.Restore(state);
    return false;
  }
  if (flex.basis) {
    return false;
  }
  local_context.SetUnresolvedProperty(
      CssPropertyName(CssPropertyId::kFlexBasis));
  flex.basis = ConsumeFlexBasis(stream, context, local_context,
                                CssCalcSizeKeywords::kNoCalcSize);
  // A number after the basis is no flex-shrink.
  if (flex.basis && flex.grow && !flex.shrink) {
    flex.shrink = CssNumericLiteralValue::Create(1, CssUnit::kNumber);
  }
  return flex.basis != nullptr;
}

// normal | [ [ size | inline-size ] || scroll-state || anchored ]
scoped_refptr<const CssValue> ConsumeContainerType(CssTokenStream& stream) {
  if (Keyword normal = ConsumeIdent<CssValueId::kNormal>(stream)) {
    return normal;
  }
  Keyword size;
  Keyword scroll_state;
  Keyword anchored;
  while (
      (!size &&
       (size = ConsumeIdent<CssValueId::kSize, CssValueId::kInlineSize>(
            stream))) ||
      (!scroll_state &&
       (scroll_state = ConsumeIdent<CssValueId::kScrollState>(stream))) ||
      (!anchored && (anchored = ConsumeIdent<CssValueId::kAnchored>(stream)))) {
  }
  return SpaceSeparated({size, scroll_state, anchored});
}

// One of the pan-x, pan-y and pinch-zoom of touch-action that are not there
// yet.
bool ConsumePan(CssTokenStream& stream,
                Keyword& pan_x,
                Keyword& pan_y,
                Keyword& pinch_zoom) {
  return (!pan_x &&
          (pan_x = ConsumeIdent<CssValueId::kPanX, CssValueId::kPanRight,
                                CssValueId::kPanLeft>(stream))) ||
         (!pan_y &&
          (pan_y = ConsumeIdent<CssValueId::kPanY, CssValueId::kPanDown,
                                CssValueId::kPanUp>(stream))) ||
         (!pinch_zoom &&
          (pinch_zoom = ConsumeIdent<CssValueId::kPinchZoom>(stream)));
}

Keyword ConsumePageSize(CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kA3, CssValueId::kA4, CssValueId::kA5,
                      CssValueId::kB4, CssValueId::kB5, CssValueId::kJisB5,
                      CssValueId::kJisB4, CssValueId::kLedger,
                      CssValueId::kLegal, CssValueId::kLetter>(stream);
}

Keyword ConsumeScrollSnapPosition(CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kNone, CssValueId::kStart, CssValueId::kEnd,
                      CssValueId::kCenter>(stream);
}

// A break as an old property has it, which `shorthand` is now, where `always`
// stands for a page or a column. Adds it to `longhand`, if it is there.
bool AddBreak(CssPropertyId shorthand,
              CssPropertyId longhand,
              Keyword value,
              CssValueId always,
              bool important,
              std::vector<CssPropertyValue>& properties) {
  if (!value) {
    return false;
  }
  if (IsKeyword(value, CssValueId::kAlways)) {
    value = MakeKeyword(always);
  }
  AddProperty(longhand, shorthand, std::move(value), important,
              IsImplicitProperty::kNotImplicit, properties);
  return true;
}

// https://drafts.csswg.org/css-break/#page-break-properties
bool ParsePageBreak(CssPropertyId shorthand,
                    CssPropertyId longhand,
                    bool important,
                    CssTokenStream& stream,
                    std::vector<CssPropertyValue>& properties) {
  return AddBreak(
      shorthand, longhand,
      ConsumeIdent<CssValueId::kAlways, CssValueId::kAuto, CssValueId::kAvoid,
                   CssValueId::kLeft, CssValueId::kRight>(stream),
      CssValueId::kPage, important, properties);
}

bool ParseColumnBreak(CssPropertyId shorthand,
                      CssPropertyId longhand,
                      bool important,
                      CssTokenStream& stream,
                      std::vector<CssPropertyValue>& properties) {
  return AddBreak(
      shorthand, longhand,
      ConsumeIdent<CssValueId::kAlways, CssValueId::kAuto, CssValueId::kAvoid>(
          stream),
      CssValueId::kColumn, important, properties);
}

bool ParseBreakInside(CssPropertyId shorthand,
                      bool important,
                      CssTokenStream& stream,
                      std::vector<CssPropertyValue>& properties) {
  return AddBreak(shorthand, CssPropertyId::kBreakInside,
                  ConsumeIdent<CssValueId::kAuto, CssValueId::kAvoid>(stream),
                  CssValueId::kAlways, important, properties);
}

scoped_refptr<const CssValue> ConsumeInterestDelay(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword normal = ConsumeIdent<CssValueId::kNormal>(stream)) {
    return normal;
  }
  return css_parsing_utils::ConsumeTime(stream, context, local_context,
                                        CssValueRange::kNonNegative);
}

}  // namespace

namespace css_parsing_utils {

scoped_refptr<const CssValue> ConsumeColumnCount(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  return ConsumePositiveInteger(stream, context, local_context);
}

scoped_refptr<const CssValue> ConsumeColumnLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  // A number without a unit is the count in `columns`.
  return ConsumeLength(stream,
                       *context.WithMode(CssParserMode::kHtmlStandardMode),
                       local_context, CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ConsumeGapLength(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kNormal>(stream)) {
    return keyword;
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kNonNegative);
}

scoped_refptr<const CssCustomIdentValue> ConsumeSingleContainerName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssToken& token = stream.Peek();
  if (token.Id() == CssValueId::kNone || AtIdent(token, "not") ||
      AtIdent(token, "and") || AtIdent(token, "or")) {
    return nullptr;
  }
  return ConsumeCustomIdent(stream, context, local_context);
}

scoped_refptr<const CssValue> ConsumeContainerName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  CssValueList::Values names;
  while (scoped_refptr<const CssCustomIdentValue> name =
             ConsumeSingleContainerName(stream, context, local_context)) {
    names.push_back(std::move(name));
  }
  return names.empty() ? nullptr
                       : base::MakeRefCounted<CssValueList>(
                             CssValueList::Separator::kSpace, std::move(names));
}

scoped_refptr<const CssValue> ConsumeNameScope(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  if (ConsumeIdent<CssValueId::kAll>(stream)) {
    return base::MakeRefCounted<CssScopedKeywordValue>(CssValueId::kAll);
  }
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeDashedIdent(stream, context, local_context);
  });
}

scoped_refptr<const CssValue> ConsumePositionTryFallbacks(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  return ConsumeCommaSeparatedList(
      stream, [&]() -> scoped_refptr<const CssValue> {
        if (scoped_refptr<const CssValue> value =
                ConsumeDashedIdentOrTactic(stream, context, local_context)) {
          return value;
        }
        return ConsumePositionArea(stream, /*allow_any_keyword=*/false);
      });
}

}  // namespace css_parsing_utils

namespace css_property_parsers {

scoped_refptr<const CssValue> ParseAnchorName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  return ConsumeCommaSeparatedList(stream, [&] {
    return ConsumeDashedIdent(stream, context, local_context);
  });
}

bool ParseColumns(bool important,
                  CssTokenStream& stream,
                  const CssParserContext& context,
                  CssParserLocalContext& local_context,
                  std::vector<CssPropertyValue>& properties) {
  scoped_refptr<const CssValue> width;
  scoped_refptr<const CssValue> count;
  if (!ConsumeColumnWidthOrCount(stream, context, local_context, width,
                                 count)) {
    return false;
  }
  ConsumeColumnWidthOrCount(stream, context, local_context, width, count);
  scoped_refptr<const CssValue> height;
  if (ConsumeSlashIncludingWhitespace(stream)) {
    height = ConsumeIdent<CssValueId::kAuto>(stream);
    if (!height) {
      height = ConsumeLength(stream, context, local_context,
                             CssValueRange::kNonNegative);
    }
    if (!height) {
      return false;
    }
  }
  // As in Blink, its longhands do not say which shorthand they are of.
  const auto add = [&](CssPropertyId longhand,
                       scoped_refptr<const CssValue> value) {
    AddProperty(longhand, CssPropertyId::kInvalid,
                value ? std::move(value) : MakeKeyword(CssValueId::kAuto),
                important, IsImplicitProperty::kNotImplicit, properties);
  };
  add(CssPropertyId::kColumnWidth, std::move(width));
  add(CssPropertyId::kColumnCount, std::move(count));
  add(CssPropertyId::kColumnHeight, std::move(height));
  add(CssPropertyId::kColumnWrap, nullptr);
  return true;
}

// none | strict | content | [ [ size | inline-size ] || layout || style ||
// paint ]
scoped_refptr<const CssValue> ParseContain(CssTokenStream& stream,
                                           const CssParserContext&,
                                           CssParserLocalContext&) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  if (Keyword keyword =
          ConsumeIdent<CssValueId::kStrict, CssValueId::kContent>(stream)) {
    return SpaceSeparated({keyword});
  }
  Keyword size;
  Keyword layout;
  Keyword style;
  Keyword paint;
  while ((!size &&
          (size = ConsumeIdent<CssValueId::kSize, CssValueId::kInlineSize>(
               stream))) ||
         (!layout && (layout = ConsumeIdent<CssValueId::kLayout>(stream))) ||
         (!style && (style = ConsumeIdent<CssValueId::kStyle>(stream))) ||
         (!paint && (paint = ConsumeIdent<CssValueId::kPaint>(stream)))) {
  }
  return SpaceSeparated({size, layout, style, paint});
}

bool ParseContainer(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  scoped_refptr<const CssValue> name =
      ConsumeContainerName(stream, context, local_context);
  if (!name) {
    return false;
  }
  scoped_refptr<const CssValue> type = ConsumeSlashIncludingWhitespace(stream)
                                           ? ConsumeContainerType(stream)
                                           : MakeKeyword(CssValueId::kNormal);
  if (!type) {
    return false;
  }
  AddProperty(CssPropertyId::kContainerName, CssPropertyId::kContainer,
              std::move(name), important, IsImplicitProperty::kNotImplicit,
              properties);
  AddProperty(CssPropertyId::kContainerType, CssPropertyId::kContainer,
              std::move(type), important, IsImplicitProperty::kNotImplicit,
              properties);
  return true;
}

scoped_refptr<const CssValue> ParseContainerType(CssTokenStream& stream,
                                                 const CssParserContext&,
                                                 CssParserLocalContext&) {
  return ConsumeContainerType(stream);
}

// none | [ <'flex-grow'> <'flex-shrink'>? || <'flex-basis'> ]
bool ParseFlex(bool important,
               CssTokenStream& stream,
               const CssParserContext& context,
               CssParserLocalContext& local_context,
               std::vector<CssPropertyValue>& properties) {
  Flex flex;
  if (ConsumeIdent<CssValueId::kNone>(stream)) {
    flex.grow = CssNumericLiteralValue::Create(0, CssUnit::kNumber);
    flex.shrink = flex.grow;
    flex.basis = MakeKeyword(CssValueId::kAuto);
  } else {
    while (ConsumeFlexValue(stream, context, local_context, flex)) {
    }
    if (!flex.grow && !flex.basis) {
      return false;
    }
    if (!flex.grow) {
      flex.grow = CssNumericLiteralValue::Create(1, CssUnit::kNumber);
    }
    if (!flex.shrink) {
      flex.shrink = CssNumericLiteralValue::Create(1, CssUnit::kNumber);
    }
    if (!flex.basis) {
      flex.basis = CssNumericLiteralValue::Create(0, CssUnit::kPercentage);
    }
  }
  const auto add = [&](CssPropertyId longhand,
                       scoped_refptr<const CssValue> value) {
    AddProperty(longhand, CssPropertyId::kFlex, std::move(value), important,
                IsImplicitProperty::kNotImplicit, properties);
  };
  add(CssPropertyId::kFlexGrow, std::move(flex.grow));
  add(CssPropertyId::kFlexShrink, std::move(flex.shrink));
  add(CssPropertyId::kFlexBasis, std::move(flex.basis));
  return true;
}

scoped_refptr<const CssValue> ParseFlexBasis(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeFlexBasis(stream, context, local_context,
                          CssCalcSizeKeywords::kWithAutoAndContent);
}

scoped_refptr<const CssValue> ParseFlexGrow(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeNumber(stream, context, local_context,
                       CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ParseFlexLineCount(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return css_parsing_utils::ConsumePositiveInteger(stream, context,
                                                   local_context);
}

scoped_refptr<const CssValue> ParseFlexShrink(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeNumber(stream, context, local_context,
                       CssValueRange::kNonNegative);
}

// nowrap | [ wrap | wrap-reverse ] || balance
scoped_refptr<const CssValue> ParseFlexWrap(CssTokenStream& stream,
                                            const CssParserContext& context,
                                            CssParserLocalContext&) {
  if (Keyword nowrap = ConsumeIdent<CssValueId::kNowrap>(stream)) {
    return nowrap;
  }
  const bool allows_balance =
      context.features().IsEnabled(RuntimeFeature::kFlexWrapBalance);
  Keyword wrap;
  Keyword balance;
  while ((!wrap &&
          (wrap = ConsumeIdent<CssValueId::kWrap, CssValueId::kWrapReverse>(
               stream))) ||
         (allows_balance && !balance &&
          (balance = ConsumeIdent<CssValueId::kBalance>(stream)))) {
  }
  if (!balance) {
    return wrap;
  }
  if (!IsKeyword(wrap, CssValueId::kWrapReverse)) {
    return balance;
  }
  return SpaceSeparated({wrap, balance});
}

bool ParseGap(bool important,
              CssTokenStream& stream,
              const CssParserContext& context,
              CssParserLocalContext& local_context,
              std::vector<CssPropertyValue>& properties) {
  local_context.SetUnresolvedProperty(CssPropertyName(CssPropertyId::kRowGap));
  scoped_refptr<const CssValue> row =
      ConsumeGapLength(stream, context, local_context);
  if (!row) {
    return false;
  }
  local_context.SetUnresolvedProperty(
      CssPropertyName(CssPropertyId::kColumnGap));
  scoped_refptr<const CssValue> column =
      ConsumeGapLength(stream, context, local_context);
  if (!column) {
    column = row;
  }
  AddProperty(CssPropertyId::kRowGap, CssPropertyId::kGap, std::move(row),
              important, IsImplicitProperty::kNotImplicit, properties);
  AddProperty(CssPropertyId::kColumnGap, CssPropertyId::kGap, std::move(column),
              important, IsImplicitProperty::kNotImplicit, properties);
  return true;
}

scoped_refptr<const CssValue> ParseInterestDelayEnd(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeInterestDelay(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseInterestDelayStart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeInterestDelay(stream, context, local_context);
}

scoped_refptr<const CssValue> ParsePage(CssTokenStream& stream,
                                        const CssParserContext& context,
                                        CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  return ConsumeCustomIdent(stream, context, local_context);
}

bool ParsePageBreakAfter(bool important,
                         CssTokenStream& stream,
                         const CssParserContext&,
                         CssParserLocalContext&,
                         std::vector<CssPropertyValue>& properties) {
  return ParsePageBreak(CssPropertyId::kPageBreakAfter,
                        CssPropertyId::kBreakAfter, important, stream,
                        properties);
}

bool ParsePageBreakBefore(bool important,
                          CssTokenStream& stream,
                          const CssParserContext&,
                          CssParserLocalContext&,
                          std::vector<CssPropertyValue>& properties) {
  return ParsePageBreak(CssPropertyId::kPageBreakBefore,
                        CssPropertyId::kBreakBefore, important, stream,
                        properties);
}

bool ParsePageBreakInside(bool important,
                          CssTokenStream& stream,
                          const CssParserContext&,
                          CssParserLocalContext&,
                          std::vector<CssPropertyValue>& properties) {
  return ParseBreakInside(CssPropertyId::kPageBreakInside, important, stream,
                          properties);
}

scoped_refptr<const CssValue> ParsePositionAnchor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto, CssValueId::kNone,
                                     CssValueId::kNormal>(stream)) {
    return keyword;
  }
  return ConsumeDashedIdent(stream, context, local_context);
}

scoped_refptr<const CssValue> ParsePositionArea(CssTokenStream& stream,
                                                const CssParserContext&,
                                                CssParserLocalContext&) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  return css_parsing_utils::ConsumePositionArea(stream,
                                                /*allow_any_keyword=*/false);
}

// <'position-try-order'>? <'position-try-fallbacks'>
bool ParsePositionTry(bool important,
                      CssTokenStream& stream,
                      const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      std::vector<CssPropertyValue>& properties) {
  scoped_refptr<const CssValue> order = css_parsing_utils::ParseLonghand(
      CssPropertyId::kPositionTryOrder, context, local_context, stream);
  scoped_refptr<const CssValue> fallbacks = css_parsing_utils::ParseLonghand(
      CssPropertyId::kPositionTryFallbacks, context, local_context, stream);
  if (!fallbacks) {
    return false;
  }
  AddProperty(CssPropertyId::kPositionTryOrder, CssPropertyId::kPositionTry,
              order ? std::move(order)
                    : InitialCssValue(CssPropertyId::kPositionTryOrder),
              important, IsImplicitProperty::kNotImplicit, properties);
  AddProperty(CssPropertyId::kPositionTryFallbacks, CssPropertyId::kPositionTry,
              std::move(fallbacks), important, IsImplicitProperty::kNotImplicit,
              properties);
  return true;
}

// always | [ anchor-valid || anchor-visible || no-overflow ]
scoped_refptr<const CssValue> ParsePositionVisibility(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext&) {
  if (Keyword always = ConsumeIdent<CssValueId::kAlways>(stream)) {
    return always;
  }
  const bool is_singular = context.features().IsEnabled(
      RuntimeFeature::kPositionVisibilitySingularValues);
  const bool allows_valid = context.features().IsEnabled(
      RuntimeFeature::kCSSPositionVisibilityAnchorValid);
  const auto consume_visible = [&] {
    // The plural is the older name.
    Keyword visible = ConsumeIdent<CssValueId::kAnchorsVisible>(stream);
    if (!is_singular) {
      return visible;
    }
    return visible ? MakeKeyword(CssValueId::kAnchorVisible)
                   : ConsumeIdent<CssValueId::kAnchorVisible>(stream);
  };
  Keyword valid;
  Keyword visible;
  Keyword no_overflow;
  while ((allows_valid && !valid &&
          (valid = ConsumeIdent<CssValueId::kAnchorValid>(stream))) ||
         (!visible && (visible = consume_visible())) ||
         (!no_overflow &&
          (no_overflow = ConsumeIdent<CssValueId::kNoOverflow>(stream)))) {
  }
  return SpaceSeparated({valid, visible, no_overflow});
}

scoped_refptr<const CssValue> ParseScrollbarGutter(CssTokenStream& stream,
                                                   const CssParserContext&,
                                                   CssParserLocalContext&) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  Keyword stable;
  Keyword both_edges;
  while ((!stable && (stable = ConsumeIdent<CssValueId::kStable>(stream))) ||
         (!both_edges &&
          (both_edges = ConsumeIdent<CssValueId::kBothEdges>(stream)))) {
  }
  if (!stable || !both_edges) {
    return stable;
  }
  return SpaceSeparated({stable, both_edges});
}

scoped_refptr<const CssValue> ParseScrollMarkerGroup(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext&) {
  Keyword position =
      ConsumeIdent<CssValueId::kNone, CssValueId::kAfter, CssValueId::kBefore>(
          stream);
  // As in Blink, `!important` can follow `none` or a mode, but no position.
  if (!position || IsKeyword(position, CssValueId::kNone) || stream.AtEnd()) {
    return position;
  }
  if (!context.features().IsEnabled(
          RuntimeFeature::kCSSScrollMarkerGroupModes)) {
    return nullptr;
  }
  Keyword mode = ConsumeIdent<CssValueId::kTabs, CssValueId::kLinks>(stream);
  return mode ? base::MakeRefCounted<CssValuePair>(
                    std::move(position), std::move(mode),
                    CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues)
              : nullptr;
}

scoped_refptr<const CssValue> ParseScrollSnapAlign(CssTokenStream& stream,
                                                   const CssParserContext&,
                                                   CssParserLocalContext&) {
  Keyword block = ConsumeScrollSnapPosition(stream);
  if (!block) {
    return nullptr;
  }
  Keyword inline_position = ConsumeScrollSnapPosition(stream);
  if (!inline_position) {
    return block;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(block), std::move(inline_position),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

// none | [ x | y | block | inline | both | pair ] [ mandatory | proximity ]?
scoped_refptr<const CssValue> ParseScrollSnapType(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext&) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  Keyword axis =
      ConsumeIdent<CssValueId::kX, CssValueId::kY, CssValueId::kBlock,
                   CssValueId::kInline, CssValueId::kBoth>(stream);
  if (!axis &&
      context.features().IsEnabled(RuntimeFeature::kCSSScrollSnapTypePair)) {
    axis = ConsumeIdent<CssValueId::kPair>(stream);
  }
  if (!axis) {
    return nullptr;
  }
  Keyword strictness =
      ConsumeIdent<CssValueId::kProximity, CssValueId::kMandatory>(stream);
  if (!IsKeyword(strictness, CssValueId::kMandatory)) {
    return axis;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(axis), std::move(strictness),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

// auto | <length>{1,2} | [ <page-size> || [ portrait | landscape ] ]
scoped_refptr<const CssValue> ParseSize(CssTokenStream& stream,
                                        const CssParserContext& context,
                                        CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto>(stream)) {
    return SpaceSeparated({keyword});
  }
  if (scoped_refptr<const CssValue> width = ConsumeLength(
          stream, context, local_context, CssValueRange::kNonNegative)) {
    return SpaceSeparated({width, ConsumeLength(stream, context, local_context,
                                                CssValueRange::kNonNegative)});
  }
  Keyword page_size = ConsumePageSize(stream);
  Keyword orientation =
      ConsumeIdent<CssValueId::kPortrait, CssValueId::kLandscape>(stream);
  if (!page_size) {
    page_size = ConsumePageSize(stream);
  }
  if (page_size && IsKeyword(orientation, CssValueId::kPortrait)) {
    orientation = nullptr;
  }
  return SpaceSeparated({page_size, orientation});
}

// auto | none | manipulation | [ [ pan-x | pan-left | pan-right ] || [ pan-y |
// pan-up | pan-down ] || pinch-zoom ]
scoped_refptr<const CssValue> ParseTouchAction(CssTokenStream& stream,
                                               const CssParserContext&,
                                               CssParserLocalContext&) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto, CssValueId::kNone,
                                     CssValueId::kManipulation>(stream)) {
    return SpaceSeparated({keyword});
  }
  Keyword pan_x;
  Keyword pan_y;
  Keyword pinch_zoom;
  while (ConsumePan(stream, pan_x, pan_y, pinch_zoom)) {
  }
  return SpaceSeparated({pan_x, pan_y, pinch_zoom});
}

scoped_refptr<const CssValue> ParseViewTransitionClass(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword none = ConsumeIdent<CssValueId::kNone>(stream)) {
    return none;
  }
  CssValueList::Values names;
  while (stream.Peek().Id() != CssValueId::kNone) {
    scoped_refptr<const CssValue> name =
        ConsumeCustomIdent(stream, context, local_context);
    if (!name) {
      break;
    }
    names.push_back(std::move(name));
  }
  return names.empty() ? nullptr
                       : base::MakeRefCounted<CssValueList>(
                             CssValueList::Separator::kSpace, std::move(names));
}

scoped_refptr<const CssValue> ParseViewTransitionGroup(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kNormal, CssValueId::kNearest,
                                     CssValueId::kContain>(stream)) {
    return keyword;
  }
  return ConsumeCustomIdent(stream, context, local_context);
}

// `auto` is for a feature that Chrome has off.
scoped_refptr<const CssValue> ParseViewTransitionName(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword keyword =
          ConsumeIdent<CssValueId::kNone, CssValueId::kMatchElement>(stream)) {
    return keyword;
  }
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return nullptr;
  }
  return ConsumeCustomIdent(stream, context, local_context);
}

scoped_refptr<const CssValue> ParseWebkitBoxFlex(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeNumber(stream, context, local_context, CssValueRange::kAll);
}

bool ParseWebkitColumnBreakAfter(bool important,
                                 CssTokenStream& stream,
                                 const CssParserContext&,
                                 CssParserLocalContext&,
                                 std::vector<CssPropertyValue>& properties) {
  return ParseColumnBreak(CssPropertyId::kWebkitColumnBreakAfter,
                          CssPropertyId::kBreakAfter, important, stream,
                          properties);
}

bool ParseWebkitColumnBreakBefore(bool important,
                                  CssTokenStream& stream,
                                  const CssParserContext&,
                                  CssParserLocalContext&,
                                  std::vector<CssPropertyValue>& properties) {
  return ParseColumnBreak(CssPropertyId::kWebkitColumnBreakBefore,
                          CssPropertyId::kBreakBefore, important, stream,
                          properties);
}

bool ParseWebkitColumnBreakInside(bool important,
                                  CssTokenStream& stream,
                                  const CssParserContext&,
                                  CssParserLocalContext&,
                                  std::vector<CssPropertyValue>& properties) {
  return ParseBreakInside(CssPropertyId::kWebkitColumnBreakInside, important,
                          stream, properties);
}

// auto | [ scroll-position | contents | <custom-ident> ]#
scoped_refptr<const CssValue> ParseWillChange(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (Keyword keyword = ConsumeIdent<CssValueId::kAuto>(stream)) {
    return keyword;
  }
  return ConsumeCommaSeparatedList(
      stream, [&]() -> scoped_refptr<const CssValue> {
        if (Keyword keyword =
                ConsumeIdent<CssValueId::kContents,
                             CssValueId::kScrollPosition>(stream)) {
          return keyword;
        }
        const CssToken& token = stream.Peek();
        if (token.type != CssTokenType::kIdent ||
            token.Id() == CssValueId::kNone || token.Id() == CssValueId::kAll ||
            token.Id() == CssValueId::kAuto ||
            UnresolvedCssPropertyId(token.value, context.features()) ==
                CssPropertyId::kWillChange) {
          return nullptr;
        }
        return ConsumeCustomIdent(stream, context, local_context);
      });
}

}  // namespace css_property_parsers

}  // namespace mitto
