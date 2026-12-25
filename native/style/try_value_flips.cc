// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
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
// Upstream: third_party/blink/renderer/core/css/try_value_flips.h
// Upstream: third_party/blink/renderer/core/css/try_value_flips.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc

#include "mitto/style/try_value_flips.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/css_anchor_parsing.h"
#include "mitto/css/css_anchor_query.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/css_flip_revert_value.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

namespace {

using LogicalKeywords = TryTacticTransform::LogicalSides<CssValueId>;

enum class Axis {
  kInline,
  kBlock,
};

Axis OtherAxis(Axis axis) {
  return axis == Axis::kInline ? Axis::kBlock : Axis::kInline;
}

// The axis that is horizontal, or the one that is vertical.
Axis AxisOf(bool is_horizontal, WritingDirectionMode writing_direction) {
  return is_horizontal == writing_direction.IsHorizontal() ? Axis::kInline
                                                           : Axis::kBlock;
}

// Whether the transform turns that axis around.
bool IsFlipped(Axis axis, const TryTacticTransform& transform) {
  return axis == Axis::kInline ? transform.FlippedInline()
                               : transform.FlippedBlock();
}

// One keyword for each side of a box.
struct PhysicalKeywords {
  CssValueId left;
  CssValueId right;
  CssValueId top;
  CssValueId bottom;
};

struct StartEndKeywords {
  CssValueId start;
  CssValueId end;
};

// The keywords of position-area that name sides. Those of the x- and the
// y-axis can go in as if their start was left and top, as what is turned around
// on the way to the logical sides is turned back on the way from them.
constexpr PhysicalKeywords kPhysicalAreas[] = {
    {CssValueId::kLeft, CssValueId::kRight, CssValueId::kTop,
     CssValueId::kBottom},
    {CssValueId::kSpanLeft, CssValueId::kSpanRight, CssValueId::kSpanTop,
     CssValueId::kSpanBottom},
    {CssValueId::kXStart, CssValueId::kXEnd, CssValueId::kYStart,
     CssValueId::kYEnd},
    {CssValueId::kSpanXStart, CssValueId::kSpanXEnd, CssValueId::kSpanYStart,
     CssValueId::kSpanYEnd},
    {CssValueId::kSelfXStart, CssValueId::kSelfXEnd, CssValueId::kSelfYStart,
     CssValueId::kSelfYEnd},
    {CssValueId::kSpanSelfXStart, CssValueId::kSpanSelfXEnd,
     CssValueId::kSpanSelfYStart, CssValueId::kSpanSelfYEnd},
};
constexpr LogicalKeywords kLogicalAreas[] = {
    {CssValueId::kInlineStart, CssValueId::kInlineEnd, CssValueId::kBlockStart,
     CssValueId::kBlockEnd},
    {CssValueId::kSpanInlineStart, CssValueId::kSpanInlineEnd,
     CssValueId::kSpanBlockStart, CssValueId::kSpanBlockEnd},
    {CssValueId::kSelfInlineStart, CssValueId::kSelfInlineEnd,
     CssValueId::kSelfBlockStart, CssValueId::kSelfBlockEnd},
    {CssValueId::kSpanSelfInlineStart, CssValueId::kSpanSelfInlineEnd,
     CssValueId::kSpanSelfBlockStart, CssValueId::kSpanSelfBlockEnd},
};
constexpr StartEndKeywords kStartEndAreas[] = {
    {CssValueId::kStart, CssValueId::kEnd},
    {CssValueId::kSpanStart, CssValueId::kSpanEnd},
    {CssValueId::kSelfStart, CssValueId::kSelfEnd},
    {CssValueId::kSpanSelfStart, CssValueId::kSpanSelfEnd},
};
constexpr StartEndKeywords kStartEndAlignments[] = {
    {CssValueId::kLeft, CssValueId::kRight},
    {CssValueId::kStart, CssValueId::kEnd},
    {CssValueId::kSelfStart, CssValueId::kSelfEnd},
    {CssValueId::kFlexStart, CssValueId::kFlexEnd},
};

// The other of two, or `id` if it is neither.
CssValueId Swap(CssValueId id, const StartEndKeywords& keywords) {
  return id == keywords.start ? keywords.end
         : id == keywords.end ? keywords.start
                              : id;
}

// Where the transform takes `id`, one of `keywords` or none of them.
CssValueId TransformPhysicalKeyword(CssValueId id,
                                    const PhysicalKeywords& keywords,
                                    const TryTacticTransform& transform,
                                    WritingDirectionMode writing_direction) {
  const PhysicalToLogical<CssValueId> logical(writing_direction, keywords.top,
                                              keywords.right, keywords.bottom,
                                              keywords.left);
  const LogicalToPhysical<CssValueId> transformed =
      transform.Transform(LogicalKeywords{.inline_start = logical.InlineStart(),
                                          .inline_end = logical.InlineEnd(),
                                          .block_start = logical.BlockStart(),
                                          .block_end = logical.BlockEnd()},
                          writing_direction);
  return id == keywords.left     ? transformed.Left()
         : id == keywords.right  ? transformed.Right()
         : id == keywords.top    ? transformed.Top()
         : id == keywords.bottom ? transformed.Bottom()
                                 : id;
}

CssValueId TransformLogicalKeyword(CssValueId id,
                                   const LogicalKeywords& keywords,
                                   const TryTacticTransform& transform) {
  const LogicalKeywords transformed = transform.Transform(keywords);
  return id == keywords.inline_start  ? transformed.inline_start
         : id == keywords.inline_end  ? transformed.inline_end
         : id == keywords.block_start ? transformed.block_start
         : id == keywords.block_end   ? transformed.block_end
                                      : id;
}

// DeterminePropertyAxis(): the axis of a physical property.
Axis AxisOfProperty(CssPropertyId property_id,
                    WritingDirectionMode writing_direction) {
  switch (property_id) {
    case CssPropertyId::kLeft:
    case CssPropertyId::kRight:
    case CssPropertyId::kMarginLeft:
    case CssPropertyId::kMarginRight:
    case CssPropertyId::kJustifySelf:
    case CssPropertyId::kWidth:
    case CssPropertyId::kMaxWidth:
    case CssPropertyId::kMinWidth:
      return AxisOf(/*is_horizontal=*/true, writing_direction);
    case CssPropertyId::kTop:
    case CssPropertyId::kBottom:
    case CssPropertyId::kMarginTop:
    case CssPropertyId::kMarginBottom:
    case CssPropertyId::kAlignSelf:
    case CssPropertyId::kHeight:
    case CssPropertyId::kMaxHeight:
    case CssPropertyId::kMinHeight:
      return AxisOf(/*is_horizontal=*/false, writing_direction);
    default:
      NOTREACHED();
  }
}

// DetermineValueAxis(): the axis of a keyword of position-area, or nullopt if
// it can be of either.
std::optional<Axis> AxisOfArea(CssValueId id,
                               WritingDirectionMode writing_direction) {
  for (const PhysicalKeywords& keywords : kPhysicalAreas) {
    if (id == keywords.left || id == keywords.right) {
      return AxisOf(/*is_horizontal=*/true, writing_direction);
    }
    if (id == keywords.top || id == keywords.bottom) {
      return AxisOf(/*is_horizontal=*/false, writing_direction);
    }
  }
  for (const LogicalKeywords& keywords : kLogicalAreas) {
    if (id == keywords.inline_start || id == keywords.inline_end) {
      return Axis::kInline;
    }
    if (id == keywords.block_start || id == keywords.block_end) {
      return Axis::kBlock;
    }
  }
  return std::nullopt;
}

// TransformPositionAreaKeyword(): `id` stands for `axis`.
CssValueId TransformArea(CssValueId id,
                         Axis axis,
                         const TryTacticTransform& transform,
                         WritingDirectionMode writing_direction) {
  for (const PhysicalKeywords& keywords : kPhysicalAreas) {
    if (id == keywords.left || id == keywords.right || id == keywords.top ||
        id == keywords.bottom) {
      return TransformPhysicalKeyword(id, keywords, transform,
                                      writing_direction);
    }
  }
  for (const LogicalKeywords& keywords : kLogicalAreas) {
    if (id == keywords.inline_start || id == keywords.inline_end ||
        id == keywords.block_start || id == keywords.block_end) {
      return TransformLogicalKeyword(id, keywords, transform);
    }
  }
  if (IsFlipped(axis, transform)) {
    for (const StartEndKeywords& keywords : kStartEndAreas) {
      if (id == keywords.start || id == keywords.end) {
        return Swap(id, keywords);
      }
    }
  }
  return id;
}

scoped_refptr<const CssValue> KeywordValue(CssValueId id) {
  return base::MakeRefCounted<CssIdentifierValue>(id);
}

// TransformPositionArea().
scoped_refptr<const CssValue> TransformPositionArea(
    const CssValue& value,
    const TryTacticTransform& transform,
    WritingDirectionMode writing_direction) {
  using css_parsing_utils::IsRepeatedPositionAreaValue;
  CssValueId first;
  CssValueId second;
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value)) {
    first = keyword->value_id();
    second = IsRepeatedPositionAreaValue(first) ? first : CssValueId::kSpanAll;
  } else if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    first = To<CssIdentifierValue>(pair->First()).value_id();
    second = To<CssIdentifierValue>(pair->Second()).value_id();
  } else {
    return base::WrapRefCounted(&value);
  }

  // Where one tells its axis the other is of the other axis, and where none
  // does the first is of the block axis:
  // https://drafts.csswg.org/css-anchor-position-1/#resolving-spans
  Axis first_axis = Axis::kBlock;
  if (const auto axis = AxisOfArea(first, writing_direction)) {
    first_axis = *axis;
  } else if (const auto other = AxisOfArea(second, writing_direction)) {
    first_axis = OtherAxis(*other);
  }
  CssValueId new_first =
      TransformArea(first, first_axis, transform, writing_direction);
  CssValueId new_second = TransformArea(second, OtherAxis(first_axis),
                                        transform, writing_direction);
  if (transform.FlippedStart()) {
    // So that they stay in the order of the grammar.
    std::swap(new_first, new_second);
  }
  if (first == new_first && second == new_second) {
    return base::WrapRefCounted(&value);
  }

  // One keyword where that is enough, as a parsed value has.
  if (new_first == new_second) {
    return KeywordValue(new_first);
  }
  if (new_first == CssValueId::kSpanAll &&
      !IsRepeatedPositionAreaValue(new_second)) {
    return KeywordValue(new_second);
  }
  if (new_second == CssValueId::kSpanAll &&
      !IsRepeatedPositionAreaValue(new_first)) {
    return KeywordValue(new_first);
  }
  return base::MakeRefCounted<CssValuePair>(
      KeywordValue(new_first), KeywordValue(new_second),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

// TransformSelfAlignment().
scoped_refptr<const CssValue> TransformSelfAlignment(
    const CssValue& value,
    Axis axis,
    const TryTacticTransform& transform,
    WritingDirectionMode writing_direction) {
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  const auto* const keyword =
      DynamicTo<CssIdentifierValue>(pair ? &pair->Second() : &value);
  if (!keyword) {
    return base::WrapRefCounted(&value);
  }
  const CssValueId from = keyword->value_id();
  CssValueId to = from;
  if (IsFlipped(axis, transform)) {
    for (const StartEndKeywords& keywords : kStartEndAlignments) {
      if (from == keywords.start || from == keywords.end) {
        to = Swap(from, keywords);
      }
    }
  }
  // align-self, which may get the value now, has no left and right.
  if (transform.FlippedStart() &&
      (to == CssValueId::kLeft || to == CssValueId::kRight)) {
    to = (to == CssValueId::kLeft) == writing_direction.IsLtr()
             ? CssValueId::kSelfStart
             : CssValueId::kSelfEnd;
  }
  if (from == to) {
    return base::WrapRefCounted(&value);
  }
  if (!pair) {
    return KeywordValue(to);
  }
  return base::MakeRefCounted<CssValuePair>(
      base::WrapRefCounted(&pair->First()), KeywordValue(to),
      pair->KeepIdenticalValues()
          ? CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues
          : CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

// TransformAnchorCSSValueID(): the side of an anchor() or the size of an
// anchor-size().
CssValueId TransformAnchorKeyword(CssValueId id,
                                  Axis axis,
                                  const TryTacticTransform& transform,
                                  WritingDirectionMode writing_direction) {
  static constexpr PhysicalKeywords kSides = kPhysicalAreas[0];
  static constexpr StartEndKeywords kLogicalSides[] = {
      {CssValueId::kStart, CssValueId::kEnd},
      {CssValueId::kSelfStart, CssValueId::kSelfEnd},
  };
  static constexpr StartEndKeywords kSizes[] = {
      {CssValueId::kWidth, CssValueId::kHeight},
      {CssValueId::kBlock, CssValueId::kInline},
      {CssValueId::kSelfBlock, CssValueId::kSelfInline},
  };
  id = TransformPhysicalKeyword(id, kSides, transform, writing_direction);
  if (IsFlipped(axis, transform)) {
    for (const StartEndKeywords& keywords : kLogicalSides) {
      id = Swap(id, keywords);
    }
  }
  if (transform.FlippedStart()) {
    for (const StartEndKeywords& keywords : kSizes) {
      id = Swap(id, keywords);
    }
  }
  return id;
}

// `percentage` from the other end.
scoped_refptr<const CssPrimitiveValue> SubtractFromWhole(
    const CssPrimitiveValue& percentage) {
  if (const auto* const literal =
          DynamicTo<CssNumericLiteralValue>(&percentage)) {
    return CssNumericLiteralValue::Create(100 - literal->DoubleValue(),
                                          CssUnit::kPercentage);
  }
  const CssMathFunction& function =
      To<CssMathFunctionValue>(percentage).function();
  return base::MakeRefCounted<CssMathFunctionValue>(CssMathFunction(
      CreateMathOperation(CssMathOperator::kSubtract,
                          {CreateMathLiteral(100, CssUnit::kPercentage),
                           std::make_shared<CssMathNode>(function.root())}),
      function.range()));
}

scoped_refptr<const CssPrimitiveValue> TransformAnchors(
    const CssPrimitiveValue& value,
    Axis axis,
    const TryTacticTransform& transform,
    WritingDirectionMode writing_direction);

// CSSMathExpressionNode::TransformAnchors(): null if nothing changes.
std::shared_ptr<CssMathNode> TransformAnchors(
    const CssMathNode& node,
    Axis axis,
    const TryTacticTransform& transform,
    WritingDirectionMode writing_direction) {
  if (node.kind == CssMathNode::Kind::kAnchorQuery) {
    const CssAnchorQuery& query = *node.anchor_query;
    scoped_refptr<const CssValue> value = query.value;
    if (value) {
      if (const auto* const keyword =
              DynamicTo<CssIdentifierValue>(value.get())) {
        const CssValueId to = TransformAnchorKeyword(
            keyword->value_id(), axis, transform, writing_direction);
        if (to != keyword->value_id()) {
          value = KeywordValue(to);
        }
      } else if (const auto* const percentage =
                     DynamicTo<CssPrimitiveValue>(value.get());
                 percentage && IsFlipped(axis, transform)) {
        value = SubtractFromWhole(*percentage);
      }
    }
    // The fallback can hold anchors too.
    scoped_refptr<const CssPrimitiveValue> fallback = query.fallback;
    if (fallback) {
      fallback =
          TransformAnchors(*fallback, axis, transform, writing_direction);
    }
    if (value == query.value && fallback == query.fallback) {
      return nullptr;
    }
    auto transformed = std::make_shared<CssMathNode>(node);
    transformed->anchor_query = base::MakeRefCounted<CssAnchorQuery>(
        query.type, query.anchor_specifier, std::move(value),
        std::move(fallback));
    return transformed;
  }

  std::shared_ptr<CssMathNode> result;
  for (size_t i = 0; i < node.operands.size(); ++i) {
    if (std::shared_ptr<CssMathNode> operand = TransformAnchors(
            *node.operands[i], axis, transform, writing_direction)) {
      if (!result) {
        result = std::make_shared<CssMathNode>(node);
      }
      result->operands[i] = std::move(operand);
    }
  }
  return result;
}

scoped_refptr<const CssPrimitiveValue> TransformAnchors(
    const CssPrimitiveValue& value,
    Axis axis,
    const TryTacticTransform& transform,
    WritingDirectionMode writing_direction) {
  if (const auto* const math = DynamicTo<CssMathFunctionValue>(&value)) {
    if (std::shared_ptr<const CssMathNode> root = TransformAnchors(
            math->function().root(), axis, transform, writing_direction)) {
      return base::MakeRefCounted<CssMathFunctionValue>(
          CssMathFunction(std::move(root), math->function().range()));
    }
  }
  return base::WrapRefCounted(&value);
}

// CreateFlipSet().
scoped_refptr<const CssPropertyValueSet> CreateFlipSet(
    const TryTacticTransform& transform) {
  std::vector<CssPropertyValue> declarations;
  const auto add = [&](CssPropertyId property, CssPropertyId from) {
    declarations.emplace_back(
        CssPropertyName(property),
        base::MakeRefCounted<CssFlipRevertValue>(from, transform));
  };

  // Where each side comes from rather than where it goes, hence the inverse.
  using Properties = TryTacticTransform::LogicalSides<CssPropertyId>;
  const TryTacticTransform inverse = transform.Inverse();
  const auto add_sides = [&](const Properties& to) {
    const Properties from = inverse.Transform(to);
    for (const auto& [property, source] :
         {std::pair(to.block_start, from.block_start),
          std::pair(to.block_end, from.block_end),
          std::pair(to.inline_start, from.inline_start),
          std::pair(to.inline_end, from.inline_end)}) {
      if (property != source) {
        add(property, source);
      }
    }
  };
  add_sides({.inline_start = CssPropertyId::kInsetInlineStart,
             .inline_end = CssPropertyId::kInsetInlineEnd,
             .block_start = CssPropertyId::kInsetBlockStart,
             .block_end = CssPropertyId::kInsetBlockEnd});
  add_sides({.inline_start = CssPropertyId::kMarginInlineStart,
             .inline_end = CssPropertyId::kMarginInlineEnd,
             .block_start = CssPropertyId::kMarginBlockStart,
             .block_end = CssPropertyId::kMarginBlockEnd});

  // Their values may change even where they come from the same property.
  const bool is_start_flipped = transform.FlippedStart();
  add(CssPropertyId::kAlignSelf, is_start_flipped ? CssPropertyId::kJustifySelf
                                                  : CssPropertyId::kAlignSelf);
  add(CssPropertyId::kJustifySelf, is_start_flipped
                                       ? CssPropertyId::kAlignSelf
                                       : CssPropertyId::kJustifySelf);
  add(CssPropertyId::kPositionArea, CssPropertyId::kPositionArea);

  if (is_start_flipped) {
    add(CssPropertyId::kBlockSize, CssPropertyId::kInlineSize);
    add(CssPropertyId::kInlineSize, CssPropertyId::kBlockSize);
    add(CssPropertyId::kMinBlockSize, CssPropertyId::kMinInlineSize);
    add(CssPropertyId::kMinInlineSize, CssPropertyId::kMinBlockSize);
    add(CssPropertyId::kMaxBlockSize, CssPropertyId::kMaxInlineSize);
    add(CssPropertyId::kMaxInlineSize, CssPropertyId::kMaxBlockSize);
  }
  return base::MakeRefCounted<CssPropertyValueSet>(
      std::move(declarations), CssParserMode::kHtmlStandardMode);
}

}  // namespace

TryValueFlips::TryValueFlips() = default;

TryValueFlips::~TryValueFlips() = default;

const CssPropertyValueSet* TryValueFlips::FlipSet(
    const PositionTryFallback::Tactics& tactics,
    WritingMode writing_mode) {
  // Blink asks whether there is a tactic, so that those that undo each other
  // end the process there.
  const TryTacticTransform transform(tactics, writing_mode);
  if (transform.IsIdentity()) {
    return nullptr;
  }
  scoped_refptr<const CssPropertyValueSet>& set =
      flip_sets_[transform.Index() - 1];
  if (!set) {
    set = CreateFlipSet(transform);
  }
  return set.get();
}

// static
scoped_refptr<const CssValue> TryValueFlips::FlipValue(
    CssPropertyId from_property,
    const CssValue& value,
    const TryTacticTransform& transform,
    WritingDirectionMode writing_direction) {
  if (const auto* const math = DynamicTo<CssMathFunctionValue>(&value)) {
    return TransformAnchors(*math,
                            AxisOfProperty(from_property, writing_direction),
                            transform, writing_direction);
  }
  switch (from_property) {
    case CssPropertyId::kAlignSelf:
    case CssPropertyId::kJustifySelf:
      return TransformSelfAlignment(
          value, AxisOfProperty(from_property, writing_direction), transform,
          writing_direction);
    case CssPropertyId::kPositionArea:
      return TransformPositionArea(value, transform, writing_direction);
    default:
      return base::WrapRefCounted(&value);
  }
}

}  // namespace mitto
