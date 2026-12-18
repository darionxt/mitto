// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h

#include "mitto/css/css_position_parsing.h"

#include <stddef.h>

#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_type.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"

namespace mitto::css_parsing_utils {

namespace {

// kInvalid for a value that is no keyword.
CssValueId KeywordOf(const CssValue& value) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier ? identifier->value_id() : CssValueId::kInvalid;
}

bool IsHorizontalEdge(CssValueId id) {
  return id == CssValueId::kLeft || id == CssValueId::kRight;
}

bool IsVerticalEdge(CssValueId id) {
  return id == CssValueId::kTop || id == CssValueId::kBottom;
}

CssPosition PositionFromOneValue(scoped_refptr<const CssValue> value) {
  auto center = base::MakeRefCounted<CssIdentifierValue>(CssValueId::kCenter);
  if (IsVerticalEdge(KeywordOf(*value))) {
    return {std::move(center), std::move(value)};
  }
  return {std::move(value), std::move(center)};
}

CssPosition PositionFromTwoValues(scoped_refptr<const CssValue> value1,
                                  scoped_refptr<const CssValue> value2) {
  if (IsVerticalEdge(KeywordOf(*value1)) ||
      IsHorizontalEdge(KeywordOf(*value2))) {
    return {std::move(value2), std::move(value1)};
  }
  return {std::move(value1), std::move(value2)};
}

// `values` are an edge with the offset from it or without, for each axis, or
// `center` for one of them.
CssPosition PositionFromThreeOrFourValues(
    const std::vector<scoped_refptr<const CssValue>>& values) {
  CssPosition position;
  scoped_refptr<const CssValue> center;
  for (size_t i = 0; i < values.size(); ++i) {
    scoped_refptr<const CssValue> value = values[i];
    const CssValueId id = KeywordOf(*value);
    if (id == CssValueId::kCenter) {
      center = std::move(value);
      continue;
    }
    if (i + 1 < values.size() &&
        KeywordOf(*values[i + 1]) == CssValueId::kInvalid) {
      value = base::MakeRefCounted<CssValuePair>(
          std::move(value), values[++i],
          CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
    }
    (IsHorizontalEdge(id) ? position.x : position.y) = std::move(value);
  }
  if (center) {
    (position.x ? position.y : position.x) = std::move(center);
  }
  CHECK(position.x);
  CHECK(position.y);
  return position;
}

}  // namespace

scoped_refptr<const CssValue> ConsumePositionComponent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless,
    PositionEdges& edges) {
  if (stream.Peek().type != CssTokenType::kIdent) {
    return ConsumeLengthOrPercent(stream, context, local_context,
                                  CssValueRange::kAll, unitless);
  }
  const CssValueId id = stream.Peek().Id();
  if (IsHorizontalEdge(id) || IsVerticalEdge(id)) {
    bool& is_used = IsHorizontalEdge(id) ? edges.horizontal : edges.vertical;
    if (is_used) {
      return nullptr;
    }
    is_used = true;
  } else if (id != CssValueId::kCenter) {
    return nullptr;
  }
  return ConsumeIdent(stream);
}

std::optional<CssPosition> ConsumePosition(CssTokenStream& stream,
                                           const CssParserContext& context,
                                           CssParserLocalContext& local_context,
                                           UnitlessQuirk unitless,
                                           ThreeValuePosition three_values) {
  PositionEdges edges;
  const auto consume = [&] {
    return ConsumePositionComponent(stream, context, local_context, unitless,
                                    edges);
  };
  scoped_refptr<const CssValue> value1 = consume();
  if (!value1) {
    return std::nullopt;
  }
  const CssValueId id1 = KeywordOf(*value1);
  if (id1 == CssValueId::kInvalid) {
    edges.horizontal = true;
  }

  const CssTokenStream::State after_first = stream.Save();
  scoped_refptr<const CssValue> value2 = consume();
  if (!value2) {
    return PositionFromOneValue(std::move(value1));
  }
  const CssValueId id2 = KeywordOf(*value2);

  // A third value follows an edge and its offset with a keyword, or two edges
  // with an offset.
  const CssTokenStream::State after_second = stream.Save();
  scoped_refptr<const CssValue> value3;
  const bool is_next_keyword = stream.Peek().type == CssTokenType::kIdent;
  if (id1 != CssValueId::kInvalid &&
      (id2 != CssValueId::kInvalid) != is_next_keyword &&
      (id2 != CssValueId::kInvalid ? id2 : id1) != CssValueId::kCenter) {
    value3 = consume();
  }
  scoped_refptr<const CssValue> value4;
  if (value3) {
    const CssValueId id3 = KeywordOf(*value3);
    if (id3 != CssValueId::kInvalid && id3 != CssValueId::kCenter &&
        stream.Peek().type != CssTokenType::kIdent) {
      value4 = consume();
    }
  }

  if (!value3 || (!value4 && three_values == ThreeValuePosition::kForbid)) {
    // [top | bottom] <length-percentage> is no position.
    if (edges.vertical && id2 == CssValueId::kInvalid) {
      stream.Restore(after_first);
      return PositionFromOneValue(std::move(value1));
    }
    if (value3) {
      stream.Restore(after_second);
    }
    return PositionFromTwoValues(std::move(value1), std::move(value2));
  }
  std::vector<scoped_refptr<const CssValue>> values = {
      std::move(value1), std::move(value2), std::move(value3)};
  if (value4) {
    values.push_back(std::move(value4));
  }
  return PositionFromThreeOrFourValues(values);
}

scoped_refptr<const CssValuePair> ConsumePositionPair(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  std::optional<CssPosition> position =
      ConsumePosition(stream, context, local_context);
  if (!position) {
    return nullptr;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(position->x), std::move(position->y),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

std::optional<CssPosition> ConsumeOneOrTwoValuedPosition(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  PositionEdges edges;
  scoped_refptr<const CssValue> value1 = ConsumePositionComponent(
      stream, context, local_context, UnitlessQuirk::kForbid, edges);
  if (!value1) {
    return std::nullopt;
  }
  if (KeywordOf(*value1) == CssValueId::kInvalid) {
    edges.horizontal = true;
  }
  // <length-percentage> may not follow `top` or `bottom`.
  if (edges.vertical && ConsumeLengthOrPercent(stream, context, local_context,
                                               CssValueRange::kAll)) {
    return std::nullopt;
  }
  scoped_refptr<const CssValue> value2 = ConsumePositionComponent(
      stream, context, local_context, UnitlessQuirk::kForbid, edges);
  return value2 ? PositionFromTwoValues(std::move(value1), std::move(value2))
                : PositionFromOneValue(std::move(value1));
}

scoped_refptr<const CssValue> ConsumePositionLonghand(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueId start,
    CssValueId end) {
  if (stream.Peek().type != CssTokenType::kIdent) {
    return ConsumeLengthOrPercent(stream, context, local_context,
                                  CssValueRange::kAll);
  }
  const CssValueId id = stream.Peek().Id();
  if (id != start && id != end && id != CssValueId::kCenter) {
    return nullptr;
  }
  stream.ConsumeIncludingWhitespace();
  return CssNumericLiteralValue::Create(
      id == start ? 0 : (id == end ? 100 : 50), CssUnit::kPercentage);
}

}  // namespace mitto::css_parsing_utils
