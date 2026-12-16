// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parsers of box alignment: https://drafts.csswg.org/css-align-3/
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include <stddef.h>

#include <utility>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_content_distribution_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_property_parsers.h"
#include "mitto/css/css_value_pair.h"

namespace mitto {

namespace {

using css_parsing_utils::AddProperty;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::IsImplicitProperty;

// Whether a property takes a keyword as a position.
using PositionPredicate = bool (*)(CssValueId);

using SingleValueParser =
    scoped_refptr<const CssValue> (*)(CssTokenStream&,
                                      const CssParserContext&,
                                      CssParserLocalContext&);

bool IsLeftOrRight(CssValueId id) {
  return id == CssValueId::kLeft || id == CssValueId::kRight;
}

// A position of align-items.
bool IsDefaultPosition(CssValueId id) {
  switch (id) {
    case CssValueId::kStart:
    case CssValueId::kEnd:
    case CssValueId::kCenter:
    case CssValueId::kSelfStart:
    case CssValueId::kSelfEnd:
    case CssValueId::kFlexStart:
    case CssValueId::kFlexEnd:
      return true;
    default:
      return false;
  }
}

// One of justify-items.
bool IsDefaultPositionOrSide(CssValueId id) {
  return IsDefaultPosition(id) || IsLeftOrRight(id);
}

// Whether align-items and justify-items take `anchor-center`, as align-self and
// justify-self do.
bool AllowsAnchorCenterForItems(const CssParserContext& context) {
  return !context.features().IsEnabled(
      bindings::RuntimeFeature::kDisableAnchorCenterOnAlignJustifyItems);
}

// One of align-self.
bool IsSelfPosition(CssValueId id) {
  return IsDefaultPosition(id) || id == CssValueId::kAnchorCenter;
}

// One of justify-self.
bool IsSelfPositionOrSide(CssValueId id) {
  return IsSelfPosition(id) || IsLeftOrRight(id);
}

// One of align-content.
bool IsContentPosition(CssValueId id) {
  switch (id) {
    case CssValueId::kStart:
    case CssValueId::kEnd:
    case CssValueId::kCenter:
    case CssValueId::kFlowStart:
    case CssValueId::kFlowEnd:
    case CssValueId::kFlexStart:
    case CssValueId::kFlexEnd:
      return true;
    default:
      return false;
  }
}

// One of justify-content.
bool IsContentPositionOrSide(CssValueId id) {
  return IsContentPosition(id) || IsLeftOrRight(id);
}

bool IsBaselineKeyword(CssValueId id) {
  return id == CssValueId::kFirst || id == CssValueId::kLast ||
         id == CssValueId::kBaseline;
}

scoped_refptr<const CssValue> Pair(scoped_refptr<const CssValue> first,
                                   scoped_refptr<const CssValue> second) {
  return base::MakeRefCounted<CssValuePair>(
      std::move(first), std::move(second),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

// <baseline-position>, or null with the stream anywhere.
scoped_refptr<const CssValue> ConsumeBaseline(CssTokenStream& stream) {
  scoped_refptr<const CssIdentifierValue> preference =
      ConsumeIdent<CssValueId::kFirst, CssValueId::kLast>(stream);
  scoped_refptr<const CssValue> baseline =
      ConsumeIdent<CssValueId::kBaseline>(stream);
  return baseline && preference && preference->value_id() == CssValueId::kLast
             ? Pair(std::move(preference), std::move(baseline))
             : baseline;
}

// A value of one of the properties for items, or null with the stream anywhere.
scoped_refptr<const CssValue> ConsumeItemAlignment(
    CssTokenStream& stream,
    PositionPredicate is_position) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kAuto, CssValueId::kNormal,
                       CssValueId::kStretch>(stream)) {
    return keyword;
  }
  if (scoped_refptr<const CssValue> baseline = ConsumeBaseline(stream)) {
    return baseline;
  }
  scoped_refptr<const CssValue> overflow =
      ConsumeIdent<CssValueId::kUnsafe, CssValueId::kSafe>(stream);
  if (!is_position(stream.Peek().Id())) {
    return nullptr;
  }
  scoped_refptr<const CssValue> position = ConsumeIdent(stream);
  return overflow ? Pair(std::move(overflow), std::move(position)) : position;
}

// A value of align-content or justify-content, or null. place-content goes on
// where the stream is then: before an overflow position that has no position.
scoped_refptr<const CssValue> ConsumeContentAlignment(
    CssTokenStream& stream,
    PositionPredicate is_position) {
  const auto value_of = [](CssValueId distribution, CssValueId position,
                           CssValueId overflow) {
    return base::MakeRefCounted<CssContentDistributionValue>(
        distribution, position, overflow);
  };
  if (ConsumeIdent<CssValueId::kNormal>(stream)) {
    return value_of(CssValueId::kInvalid, CssValueId::kNormal,
                    CssValueId::kInvalid);
  }
  const bool has_first = ConsumeIdent<CssValueId::kFirst>(stream) != nullptr;
  if (ConsumeIdent<CssValueId::kBaseline>(stream)) {
    return value_of(CssValueId::kInvalid, CssValueId::kBaseline,
                    CssValueId::kInvalid);
  }
  // As in Blink, a position can stand after `first`, but none of these.
  scoped_refptr<const CssIdentifierValue> overflow;
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  if (!has_first) {
    if (const scoped_refptr<const CssIdentifierValue> distribution =
            ConsumeIdent<CssValueId::kSpaceBetween, CssValueId::kSpaceAround,
                         CssValueId::kSpaceEvenly, CssValueId::kStretch>(
                stream)) {
      return value_of(distribution->value_id(), CssValueId::kInvalid,
                      CssValueId::kInvalid);
    }
    overflow = ConsumeIdent<CssValueId::kUnsafe, CssValueId::kSafe>(stream);
  }
  if (!is_position(stream.Peek().Id())) {
    stream.Restore(state);
    return nullptr;
  }
  return value_of(CssValueId::kInvalid,
                  stream.ConsumeIncludingWhitespace().Id(),
                  overflow ? overflow->value_id() : CssValueId::kInvalid);
}

// place-items and place-self, where one value that both longhands take can
// stand for two.
bool ConsumePlaceItems(CssPropertyId shorthand,
                       CssPropertyId align,
                       SingleValueParser parse_align,
                       CssPropertyId justify,
                       SingleValueParser parse_justify,
                       bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  scoped_refptr<const CssValue> align_value =
      parse_align(stream, context, local_context);
  if (!align_value) {
    return false;
  }
  scoped_refptr<const CssValue> justify_value =
      parse_justify(stream, context, local_context);
  if (!justify_value) {
    const size_t align_end = stream.Offset();
    stream.Restore(state);
    justify_value = parse_justify(stream, context, local_context);
    if (!justify_value || stream.Offset() != align_end) {
      return false;
    }
  }
  AddProperty(align, shorthand, std::move(align_value), important,
              IsImplicitProperty::kNotImplicit, properties);
  AddProperty(justify, shorthand, std::move(justify_value), important,
              IsImplicitProperty::kNotImplicit, properties);
  return true;
}

}  // namespace

namespace css_property_parsers {

scoped_refptr<const CssValue> ParseInternalAlignContentBlock(
    CssTokenStream& stream,
    const CssParserContext&,
    CssParserLocalContext&) {
  return ConsumeIdent<CssValueId::kCenter, CssValueId::kNormal>(stream);
}

scoped_refptr<const CssValue> ParseAlignContent(CssTokenStream& stream,
                                                const CssParserContext&,
                                                CssParserLocalContext&) {
  return ConsumeContentAlignment(stream, &IsContentPosition);
}

scoped_refptr<const CssValue> ParseAlignItems(CssTokenStream& stream,
                                              const CssParserContext& context,
                                              CssParserLocalContext&) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return nullptr;
  }
  return ConsumeItemAlignment(stream, AllowsAnchorCenterForItems(context)
                                          ? &IsSelfPosition
                                          : &IsDefaultPosition);
}

scoped_refptr<const CssValue> ParseAlignSelf(CssTokenStream& stream,
                                             const CssParserContext&,
                                             CssParserLocalContext&) {
  return ConsumeItemAlignment(stream, &IsSelfPosition);
}

scoped_refptr<const CssValue> ParseJustifyContent(CssTokenStream& stream,
                                                  const CssParserContext&,
                                                  CssParserLocalContext&) {
  return IsBaselineKeyword(stream.Peek().Id())
             ? nullptr
             : ConsumeContentAlignment(stream, &IsContentPositionOrSide);
}

scoped_refptr<const CssValue> ParseJustifyItems(CssTokenStream& stream,
                                                const CssParserContext& context,
                                                CssParserLocalContext&) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return nullptr;
  }
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  scoped_refptr<const CssValue> legacy =
      ConsumeIdent<CssValueId::kLegacy>(stream);
  scoped_refptr<const CssValue> position =
      ConsumeIdent<CssValueId::kCenter, CssValueId::kLeft, CssValueId::kRight>(
          stream);
  if (!legacy) {
    legacy = ConsumeIdent<CssValueId::kLegacy>(stream);
  }
  if (legacy) {
    return position ? Pair(std::move(legacy), std::move(position)) : legacy;
  }
  stream.Restore(state);
  return ConsumeItemAlignment(stream, AllowsAnchorCenterForItems(context)
                                          ? &IsSelfPositionOrSide
                                          : &IsDefaultPositionOrSide);
}

scoped_refptr<const CssValue> ParseJustifySelf(CssTokenStream& stream,
                                               const CssParserContext&,
                                               CssParserLocalContext&) {
  return ConsumeItemAlignment(stream, &IsSelfPositionOrSide);
}

bool ParsePlaceContent(bool important,
                       CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       std::vector<CssPropertyValue>& properties) {
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  const bool is_baseline = IsBaselineKeyword(stream.Peek().Id());
  scoped_refptr<const CssValue> align =
      ParseAlignContent(stream, context, local_context);
  if (!align) {
    return false;
  }
  scoped_refptr<const CssValue> justify =
      ParseJustifyContent(stream, context, local_context);
  if (!justify) {
    if (is_baseline) {
      justify = base::MakeRefCounted<CssContentDistributionValue>(
          CssValueId::kInvalid, CssValueId::kStart, CssValueId::kInvalid);
    } else {
      stream.Restore(state);
      justify = ParseJustifyContent(stream, context, local_context);
    }
  }
  if (!justify) {
    return false;
  }
  AddProperty(CssPropertyId::kAlignContent, CssPropertyId::kPlaceContent,
              std::move(align), important, IsImplicitProperty::kNotImplicit,
              properties);
  AddProperty(CssPropertyId::kJustifyContent, CssPropertyId::kPlaceContent,
              std::move(justify), important, IsImplicitProperty::kNotImplicit,
              properties);
  return true;
}

bool ParsePlaceItems(bool important,
                     CssTokenStream& stream,
                     const CssParserContext& context,
                     CssParserLocalContext& local_context,
                     std::vector<CssPropertyValue>& properties) {
  return ConsumePlaceItems(
      CssPropertyId::kPlaceItems, CssPropertyId::kAlignItems, &ParseAlignItems,
      CssPropertyId::kJustifyItems, &ParseJustifyItems, important, stream,
      context, local_context, properties);
}

bool ParsePlaceSelf(bool important,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    CssParserLocalContext& local_context,
                    std::vector<CssPropertyValue>& properties) {
  return ConsumePlaceItems(CssPropertyId::kPlaceSelf, CssPropertyId::kAlignSelf,
                           &ParseAlignSelf, CssPropertyId::kJustifySelf,
                           &ParseJustifySelf, important, stream, context,
                           local_context, properties);
}

}  // namespace css_property_parsers

}  // namespace mitto
