// Copyright (C) 2004, 2005, 2006 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2004, 2005, 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Rob Buis <buis@kde.org>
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
// Copyright (C) 2014 Google Inc. All rights reserved.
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

#include "mitto/dom/svg_length.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_svg_animated_length.h"
#include "mitto/bindings/v8_svg_length.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_tokenizer.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/document.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_resolver.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The interface's unit type constants.
constexpr uint16_t kLengthTypeUnknown = 0;
constexpr uint16_t kLengthTypeNumber = 1;
constexpr uint16_t kLengthTypePc = 10;

// The unit of a unit type constant, which IsValidLengthUnit() takes.
std::optional<CssUnit> UnitOfType(uint16_t type) {
  static constexpr std::array<CssUnit, 10> kUnits = {
      CssUnit::kNumber,      CssUnit::kPercentage, CssUnit::kEms,
      CssUnit::kExs,         CssUnit::kPixels,     CssUnit::kCentimeters,
      CssUnit::kMillimeters, CssUnit::kInches,     CssUnit::kPoints,
      CssUnit::kPicas,
  };
  if (type < kLengthTypeNumber || type > kLengthTypePc) {
    return std::nullopt;
  }
  return kUnits[type - kLengthTypeNumber];
}

bool IsAbsoluteUnit(CssUnit unit) {
  switch (unit) {
    case CssUnit::kNumber:
    case CssUnit::kInteger:
    case CssUnit::kPixels:
    case CssUnit::kCentimeters:
    case CssUnit::kMillimeters:
    case CssUnit::kQuarterMillimeters:
    case CssUnit::kInches:
    case CssUnit::kPoints:
    case CssUnit::kPicas:
      return true;
    default:
      return false;
  }
}

bool IsContainerUnit(CssUnit unit) {
  switch (unit) {
    case CssUnit::kContainerWidth:
    case CssUnit::kContainerHeight:
    case CssUnit::kContainerInlineSize:
    case CssUnit::kContainerBlockSize:
    case CssUnit::kContainerMin:
    case CssUnit::kContainerMax:
      return true;
    default:
      return false;
  }
}

// CSSPrimitiveValue::IsFontRelativeLength().
bool IsFontRelativeUnit(CssUnit unit) {
  switch (unit) {
    case CssUnit::kQuirkyEms:
    case CssUnit::kEms:
    case CssUnit::kExs:
    case CssUnit::kRems:
    case CssUnit::kChs:
    case CssUnit::kIcs:
    case CssUnit::kLhs:
    case CssUnit::kCaps:
    case CssUnit::kRcaps:
    case CssUnit::kRexs:
    case CssUnit::kRchs:
    case CssUnit::kRics:
    case CssUnit::kRlhs:
      return true;
    default:
      return false;
  }
}

bool IsRelativeUnit(CssUnit unit) {
  return unit == CssUnit::kPercentage || IsRelativeLengthUnit(unit);
}

// What sibling-index() and sibling-count() are for `element`, as Blink's
// NthIndexCache counts them.
void CountSiblings(const SVGElement& element,
                   CssFixedLengthResolver::Sizes& sizes) {
  int index = 1;
  for (const Element* sibling = element.PreviousElementSibling(); sibling;
       sibling = sibling->PreviousElementSibling()) {
    ++index;
  }
  int count = index;
  for (const Element* sibling = element.NextElementSibling(); sibling;
       sibling = sibling->NextElementSibling()) {
    ++count;
  }
  sizes.sibling_index = index;
  sizes.sibling_count = count;
}

// SVGLengthContext::ComputedStyleForLengthResolving(): the style of the box of
// `context`, or else of the nearest one around it, or null for none, where
// Blink has the initial style.
const ComputedStyle* StyleForLengthResolving(const SVGElement& context) {
  for (const Node* node = &context; node; node = node->ParentNode()) {
    if (const LayoutObject* const box = node->GetLayoutObject()) {
      return &box->Style();
    }
  }
  return nullptr;
}

// Calls `convert` with what the lengths of `context` go by. Where nothing
// around it has a box, its fonts are of no size, as those of the initial style
// are, and only the viewport has one.
void WithLengthResolver(
    const SVGElement& context,
    base::FunctionRef<void(const CssLengthResolver&)> convert) {
  Document& document = context.GetDocument();
  StyleEngine* const engine = document.GetStyleEngine();
  const ComputedStyle* const style = StyleForLengthResolving(context);
  if (engine && style) {
    // Nothing changes the element: the conversion marks what its containers
    // and the document's styles are asked for.
    ConvertAttributeLengths(
        const_cast<SVGElement&>(context), *style, *engine,
        [&](const CssToLengthConversionData& data) { convert(data); });
    return;
  }
  CssFixedLengthResolver::Sizes sizes;
  sizes.em = sizes.rem = sizes.ex = sizes.rex = 0;
  sizes.ch = sizes.rch = sizes.ic = sizes.ric = 0;
  if (Window* const window = document.DefaultView()) {
    const MediaValues values = MediaValuesFor(*window);
    sizes.viewport_width = values.viewport_width;
    sizes.viewport_height = values.viewport_height;
  }
  CountSiblings(context, sizes);
  convert(CssFixedLengthResolver(sizes));
}

// What a percentage of `context` goes by: the viewport around its box.
float ViewportDimension(const SVGElement& context, SVGLengthMode mode) {
  return SVGViewportResolver(context.GetLayoutObject()).ViewportDimension(mode);
}

// ConvertValueToUserUnits(): `value` in `unit` in user units.
float ConvertToUserUnits(float value,
                         SVGLengthMode mode,
                         CssUnit unit,
                         const SVGElement* context) {
  if (IsAbsoluteUnit(unit)) {
    return ClampToCssLengthRange(value * ConversionToCanonicalUnits(unit));
  }
  if (!context) {
    return 0;
  }
  if (unit == CssUnit::kPercentage) {
    return ClampToCssLengthRange(value * ViewportDimension(*context, mode) /
                                 100);
  }
  double result = 0;
  WithLengthResolver(*context, [&](const CssLengthResolver& resolver) {
    result = resolver.ComputedPixels(value, unit);
  });
  return ClampToCssLengthRange(result);
}

// ConvertValueFromUserUnits(): user units in `unit`.
float ConvertFromUserUnits(float value,
                           SVGLengthMode mode,
                           CssUnit unit,
                           const SVGElement* context) {
  if (IsAbsoluteUnit(unit)) {
    value /= ConversionToCanonicalUnits(unit);
    return value;
  }
  if (!context) {
    return 0;
  }
  if (unit == CssUnit::kPercentage) {
    const float dimension = ViewportDimension(*context, mode);
    if (!dimension) {
      return 0;
    }
    return value * 100 / dimension;
  }
  double reference = 0;
  WithLengthResolver(*context, [&](const CssLengthResolver& resolver) {
    reference = resolver.ComputedPixels(1, unit);
  });
  if (!reference) {
    return 0;
  }
  return static_cast<float>(
      std::clamp(value / reference,
                 static_cast<double>(std::numeric_limits<float>::lowest()),
                 static_cast<double>(std::numeric_limits<float>::max())));
}

// SVGLength::Value().
float ResolveToUserUnits(const SVGLengthValue& value,
                         const SVGElement* context,
                         SVGLengthMode mode) {
  // Blink puts in what a reference stands for, as the element's style has it.
  if (value.IsUnparsed()) {
    return 0;
  }
  if (value.IsNumeric()) {
    return ConvertToUserUnits(static_cast<float>(value.Number()), mode,
                              value.Unit(), context);
  }
  // ResolveValue().
  if (!context) {
    return 0;
  }
  float result = 0;
  WithLengthResolver(*context, [&](const CssLengthResolver& resolver) {
    if (!value.Math()->HasPercentage()) {
      result = ClampToCssLengthRange(value.ComputeMath(resolver));
      return;
    }
    result = ValueForLength(ConvertToLength(*value.Math(), resolver),
                            SVGViewportResolver(context->GetLayoutObject()),
                            /*zoom=*/1, mode);
  });
  return result;
}

// Blink's EnsureResolvable(): a relative length needs an element in a
// document.
bool IsResolvable(bool relative, const SVGElement* context) {
  return !relative || (context && context->IsConnected());
}

// The rest of it: brings what a relative length goes by up to date, which is
// the layout for a percentage.
void UpdateFor(bool relative, bool percentage, const SVGElement* context) {
  if (!relative) {
    return;
  }
  if (percentage) {
    context->GetDocument().UpdateStyleAndLayoutForNode(*context);
  } else {
    context->GetDocument().UpdateStyleAndLayoutTree();
  }
}

void ThrowUnresolvable(bindings::ExceptionState& exception_state) {
  exception_state.ThrowDOMException("NotSupportedError",
                                    "Could not resolve relative length.");
}

// Blink's CSSVariableParser, for a value with a reference to substitute, as
// an SVG length takes text with var(): its tokens from `begin` to `end`.
class UnparsedValueParser {
 public:
  explicit UnparsedValueParser(std::u16string_view text)
      : tokens_(TokenizeCss(text)) {
    while (!tokens_.empty() &&
           tokens_.back().type == CssTokenType::kEndOfFile) {
      tokens_.pop_back();
    }
  }

  // ConsumeUnparsedDeclaration() with a reference that it must hold, a
  // restricted value and no !important.
  bool IsValidDeclaration() {
    bool has_reference = false;
    return ConsumeValue(SkipWhitespace(0, tokens_.size()), tokens_.size(),
                        /*restricted=*/true, has_reference) &&
           has_reference;
  }

 private:
  // Where the block that starts at `index` ends, or the end of the input,
  // which closes it.
  size_t BlockEnd(size_t index, size_t end) const {
    int depth = 0;
    for (size_t i = index; i < end; ++i) {
      if (tokens_[i].block_type == CssBlockType::kBlockStart) {
        ++depth;
      } else if (tokens_[i].block_type == CssBlockType::kBlockEnd &&
                 --depth == 0) {
        return i;
      }
    }
    return end;
  }

  size_t SkipWhitespace(size_t index, size_t end) const {
    while (index < end && tokens_[index].type == CssTokenType::kWhitespace) {
      ++index;
    }
    return index;
  }

  // ConsumeUnparsedValue(): no bad token or stray closing bracket, no
  // semicolon or ! outside a block, and, when `restricted`, a {} block only
  // as the whole value.
  bool ConsumeValue(size_t begin,
                    size_t end,
                    bool restricted,
                    bool& has_reference) const {
    int depth = 0;
    size_t top_level_values = 0;
    bool has_top_level_brace = false;
    for (size_t i = begin; i < end; ++i) {
      const CssToken& token = tokens_[i];
      const bool at_top_level = depth == 0;
      if (token.type == CssTokenType::kFunction) {
        if (std::optional<bool> valid =
                ConsumeSubstitution(token.value, i, end, has_reference)) {
          if (!*valid) {
            return false;
          }
          i = BlockEnd(i, end);
          continue;
        }
      }
      if (token.block_type == CssBlockType::kBlockStart) {
        ++depth;
      } else if (token.block_type == CssBlockType::kBlockEnd) {
        if (depth == 0) {
          return false;
        }
        --depth;
      } else {
        switch (token.type) {
          case CssTokenType::kBadString:
          case CssTokenType::kBadUrl:
          // A closing bracket that closes no block.
          case CssTokenType::kRightParenthesis:
          case CssTokenType::kRightBracket:
          case CssTokenType::kRightBrace:
            return false;
          case CssTokenType::kSemicolon:
            if (depth == 0) {
              return false;
            }
            break;
          case CssTokenType::kDelimiter:
            if (token.delimiter == '!' && depth == 0) {
              return false;
            }
            break;
          default:
            break;
        }
      }
      // Blink counts whitespace as a value of its own here.
      if (restricted && at_top_level) {
        ++top_level_values;
        if (token.type == CssTokenType::kLeftBrace) {
          has_top_level_brace = true;
        }
        if (has_top_level_brace && top_level_values > 1) {
          return false;
        }
      }
    }
    return true;
  }

  // A substitution function at `index`: whether it is valid, or nothing for
  // a function that substitutes nothing.
  std::optional<bool> ConsumeSubstitution(std::u16string_view name,
                                          size_t index,
                                          size_t end,
                                          bool& has_reference) const {
    const size_t close = BlockEnd(index, end);
    const size_t begin = index + 1;
    if (name.size() > 2 && name.substr(0, 2) == u"--") {
      // An author's function, whose arguments are values.
      has_reference = true;
      return ConsumeValue(begin, close, /*restricted=*/false, has_reference);
    }
    const std::u16string lower = base::ToLowerASCII(name);
    if (lower == u"inherit") {
      // Behind CSSInheritFunction, which Chrome 157 has off.
      return false;
    }
    if (lower == u"var") {
      has_reference = true;
      return ConsumeVariableReference(begin, close, has_reference);
    }
    if (lower == u"env") {
      has_reference = true;
      return ConsumeEnvReference(begin, close, has_reference);
    }
    if (lower == u"attr") {
      has_reference = true;
      return ConsumeAttributeReference(begin, close, has_reference);
    }
    if (lower == u"if") {
      has_reference = true;
      return ConsumeIf(begin, close, has_reference);
    }
    return std::nullopt;
  }

  // The fallback after a comma, or nothing.
  bool ConsumeFallback(size_t index, size_t end, bool& has_reference) const {
    if (index == end) {
      return true;
    }
    if (tokens_[index].type != CssTokenType::kComma) {
      return false;
    }
    return ConsumeValue(index + 1, end, /*restricted=*/false, has_reference);
  }

  // ConsumeVariableReference(): a custom property's name, of "--" and one
  // character at least, and a fallback.
  bool ConsumeVariableReference(size_t begin,
                                size_t end,
                                bool& has_reference) const {
    size_t i = SkipWhitespace(begin, end);
    if (i == end || tokens_[i].type != CssTokenType::kIdent ||
        tokens_[i].value.size() < 3 || tokens_[i].value.substr(0, 2) != u"--") {
      return false;
    }
    return ConsumeFallback(SkipWhitespace(i + 1, end), end, has_reference);
  }

  // ConsumeEnvVariableReference(): a name, the indices of a variable of more
  // dimensions, and a fallback.
  bool ConsumeEnvReference(size_t begin,
                           size_t end,
                           bool& has_reference) const {
    size_t i = SkipWhitespace(begin, end);
    if (i == end || tokens_[i].type != CssTokenType::kIdent) {
      return false;
    }
    i = SkipWhitespace(i + 1, end);
    while (i < end && tokens_[i].type == CssTokenType::kNumber) {
      if (tokens_[i].numeric_value_type != CssNumericValueType::kInteger ||
          tokens_[i].numeric_value < 0) {
        return false;
      }
      i = SkipWhitespace(i + 1, end);
    }
    return ConsumeFallback(i, end, has_reference);
  }

  // ConsumeAttributeReference(): a name, a type or unit, and a fallback.
  bool ConsumeAttributeReference(size_t begin,
                                 size_t end,
                                 bool& has_reference) const {
    size_t i = SkipWhitespace(begin, end);
    if (i == end || tokens_[i].type != CssTokenType::kIdent) {
      return false;
    }
    i = SkipWhitespace(i + 1, end);
    if (i < end && tokens_[i].type == CssTokenType::kIdent) {
      i = SkipWhitespace(i + 1, end);
    } else if (i < end && tokens_[i].type == CssTokenType::kFunction) {
      i = SkipWhitespace(BlockEnd(i, end) + 1, end);
    }
    return ConsumeFallback(std::min(i, end), end, has_reference);
  }

  // ConsumeIf(): branches that semicolons part, each a condition, a colon
  // and a value.
  bool ConsumeIf(size_t begin, size_t end, bool& has_reference) const {
    size_t i = begin;
    bool any_branch = false;
    while (true) {
      i = SkipWhitespace(i, end);
      if (i == end) {
        return any_branch;
      }
      // The condition: else, or a style(), media() or supports() query that
      // not, and and or may join.
      bool has_condition = false;
      while (i < end && tokens_[i].type != CssTokenType::kColon) {
        const CssToken& token = tokens_[i];
        if (token.type == CssTokenType::kFunction ||
            token.type == CssTokenType::kLeftParenthesis) {
          i = BlockEnd(i, end);
          has_condition = true;
        } else if (token.type == CssTokenType::kIdent) {
          has_condition = has_condition || base::EqualsCaseInsensitiveASCII(
                                               token.value, u"else");
        } else if (token.type != CssTokenType::kWhitespace) {
          return false;
        }
        ++i;
      }
      if (!has_condition || i >= end) {
        return false;
      }
      size_t value_end = i + 1;
      int depth = 0;
      for (; value_end < end; ++value_end) {
        const CssToken& token = tokens_[value_end];
        if (token.block_type == CssBlockType::kBlockStart) {
          ++depth;
        } else if (token.block_type == CssBlockType::kBlockEnd) {
          --depth;
        } else if (token.type == CssTokenType::kSemicolon && depth == 0) {
          break;
        }
      }
      if (!ConsumeValue(i + 1, value_end, /*restricted=*/false,
                        has_reference)) {
        return false;
      }
      any_branch = true;
      i = value_end == end ? end : value_end + 1;
    }
  }

  std::vector<CssToken> tokens_;
};

bool IsUnparsedDeclarationWithVariable(std::u16string_view text) {
  return UnparsedValueParser(text).IsValidDeclaration();
}

}  // namespace

SVGLengthValue::SVGLengthValue(Kind kind) : kind_(kind) {}
SVGLengthValue::SVGLengthValue(const SVGLengthValue&) = default;
SVGLengthValue& SVGLengthValue::operator=(const SVGLengthValue&) = default;
SVGLengthValue::~SVGLengthValue() = default;

// static
SVGLengthValue SVGLengthValue::Literal(double value, CssUnit unit) {
  SVGLengthValue length(Kind::kLiteral);
  length.value_ = value;
  length.unit_ = unit;
  return length;
}

// static
SVGLengthValue SVGLengthValue::UnknownNumber(double value) {
  SVGLengthValue length = Literal(value, CssUnit::kNumber);
  length.unknown_number_ = true;
  return length;
}

// static
std::optional<SVGLengthValue> SVGLengthValue::Parse(
    std::u16string_view text,
    const bindings::RuntimeFeatureSet& features) {
  {
    CssTokenStream stream(text);
    stream.ConsumeWhitespace();
    const CssToken& token = stream.Peek();
    std::optional<SVGLengthValue> length;
    if (token.type == CssTokenType::kFunction) {
      CssParserContext::Options options;
      options.features = features;
      options.mode = CssParserMode::kSvgAttributeMode;
      // random() takes its key from the property.
      CssParserLocalContext local_context(CssPropertyName(CssPropertyId::kX),
                                          CssPropertyId::kInvalid);
      std::optional<CssMathFunction> math = CssMathFunction::Consume(
          stream, *base::MakeRefCounted<CssParserContext>(std::move(options)),
          local_context, CssValueRange::kAll, {.allow_percent = true});
      if (math && (math->Category() == CssCalcCategory::kLength ||
                   math->Category() == CssCalcCategory::kNumber ||
                   math->Category() == CssCalcCategory::kPercent ||
                   math->Category() == CssCalcCategory::kLengthFunction)) {
        length = SVGLengthValue(Kind::kMath);
        length->math_ =
            base::MakeRefCounted<CssMathFunctionValue>(std::move(*math));
      }
    } else if (token.type == CssTokenType::kNumber ||
               token.type == CssTokenType::kPercentage ||
               (token.type == CssTokenType::kDimension &&
                IsLengthUnit(token.unit) &&
                token.unit != CssUnit::kQuirkyEms)) {
      // SVG's attribute mode takes a number as user units.
      length = Literal(token.numeric_value, token.type == CssTokenType::kNumber
                                                ? CssUnit::kNumber
                                                : token.unit);
      stream.Consume();
    }
    if (length) {
      stream.ConsumeWhitespace();
      if (stream.Peek().type == CssTokenType::kEndOfFile) {
        return length;
      }
    }
  }
  if (!IsUnparsedDeclarationWithVariable(text)) {
    return std::nullopt;
  }
  SVGLengthValue length(Kind::kUnparsed);
  length.unparsed_ = std::u16string(
      base::TrimWhitespace(std::u16string(text), base::TRIM_ALL));
  return length;
}

uint16_t SVGLengthValue::UnitType() const {
  if (kind_ != Kind::kLiteral || unknown_number_) {
    return kLengthTypeUnknown;
  }
  for (uint16_t type = kLengthTypeNumber; type <= kLengthTypePc; ++type) {
    if (UnitOfType(type) == unit_) {
      return type;
    }
  }
  return kLengthTypeUnknown;
}

bool SVGLengthValue::IsPercentage() const {
  return kind_ == Kind::kLiteral ? unit_ == CssUnit::kPercentage
                                 : math_ && math_->IsPercentage();
}

bool SVGLengthValue::IsRelative() const {
  return IsPercentage() || (kind_ == Kind::kLiteral && IsRelativeUnit(unit_));
}

bool SVGLengthValue::IsFontRelative() const {
  return kind_ == Kind::kLiteral && IsFontRelativeUnit(unit_);
}

std::u16string SVGLengthValue::CssText() const {
  switch (kind_) {
    case Kind::kLiteral:
      return NumericLiteralCssText(value_, unit_);
    case Kind::kMath:
      return math_->CssText();
    case Kind::kUnparsed:
      return unparsed_;
  }
  NOTREACHED();
}

double SVGLengthValue::ComputeMath(const CssLengthResolver& resolver) const {
  return math_ ? math_->ComputeValueInCanonicalUnit(resolver) : 0;
}

// static
SVGLength* SVGLength::Create() {
  return bindings::MakeGarbageCollected<SVGLength>(nullptr, false);
}

// static
SVGLength* SVGLength::ForItem(SVGListItem<SVGLengthValue>& item,
                              bool read_only,
                              SVGAnimatedListBase* binding) {
  return bindings::MakeGarbageCollected<SVGLength>(item, read_only, binding);
}

// static
bindings::ScriptWrappable* SVGLength::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<SVGLength>(
      info, bindings::V8SVGLength::kWrapperTypeInfo, nullptr, false);
}

// static
SVGLength* SVGLength::CreateTearOff(SVGAnimatedLength& owner,
                                    bool is_anim_val) {
  return bindings::MakeGarbageCollected<SVGLength>(&owner, is_anim_val);
}

SVGLength::SVGLength(SVGAnimatedLength* owner, bool is_anim_val)
    : owner_(owner),
      is_anim_val_(is_anim_val),
      item_(owner ? nullptr
                  : bindings::MakeGarbageCollected<SVGListItem<SVGLengthValue>>(
                        SVGLengthValue::Literal(0, CssUnit::kNumber))) {}

SVGLength::SVGLength(SVGListItem<SVGLengthValue>& item,
                     bool read_only,
                     SVGAnimatedListBase* binding)
    : is_anim_val_(read_only), item_(&item), binding_(binding) {}

SVGLength::~SVGLength() = default;

const bindings::WrapperTypeInfo* SVGLength::GetWrapperTypeInfo() const {
  return &bindings::V8SVGLength::kWrapperTypeInfo;
}

void SVGLength::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(owner_);
  visitor->Trace(item_);
  visitor->Trace(binding_);
}

SVGListItem<SVGLengthValue>* SVGLength::ItemToInsert(
    SVGAnimatedListBase& list) {
  if (!owner_ && !is_anim_val_ && !binding_ && !item_->owner) {
    binding_ = &list;
    return item_.Get();
  }
  return bindings::MakeGarbageCollected<SVGListItem<SVGLengthValue>>(Target());
}

SVGLengthValue SVGLength::Target() const {
  return owner_ ? owner_->BaseValue() : item_->value;
}

void SVGLength::Commit(const SVGLengthValue& value) {
  if (owner_) {
    owner_->SetBaseValue(value);
    return;
  }
  item_->value = value;
  if (item_->owner) {
    item_->owner->ItemChanged(item_.Get());
  }
}

SVGElement* SVGLength::ContextElement() const {
  if (owner_) {
    return &owner_->Element();
  }
  return binding_ ? &binding_->Element() : nullptr;
}

SVGLengthMode SVGLength::Mode() const {
  if (owner_) {
    return owner_->Mode();
  }
  return binding_ ? binding_->LengthMode() : SVGLengthMode::kOther;
}

bool SVGLength::ThrowIfImmutable(
    bindings::ExceptionState& exception_state) const {
  if (!is_anim_val_) {
    return false;
  }
  exception_state.ThrowDOMException("NoModificationAllowedError",
                                    "This object is read-only.");
  return true;
}

uint16_t SVGLength::UnitType() const {
  return Target().UnitType();
}

float SVGLength::Value(bindings::ExceptionState& exception_state) const {
  const SVGLengthValue target = Target();
  // Blink gives 0 for var(), which it does not resolve here.
  if (target.IsUnparsed()) {
    return 0;
  }
  if (!IsResolvable(target.IsRelative(), ContextElement())) {
    ThrowUnresolvable(exception_state);
    return 0;
  }
  UpdateFor(target.IsRelative(), target.IsPercentage(), ContextElement());
  return ResolveToUserUnits(target, ContextElement(), Mode());
}

void SVGLength::SetValue(float value,
                         bindings::ExceptionState& exception_state) {
  if (ThrowIfImmutable(exception_state)) {
    return;
  }
  const SVGLengthValue target = Target();
  if (!target.IsNumeric() || IsContainerUnit(target.Unit())) {
    Commit(SVGLengthValue::Literal(value, CssUnit::kNumber));
    return;
  }
  if (!IsResolvable(target.IsRelative(), ContextElement())) {
    ThrowUnresolvable(exception_state);
    return;
  }
  UpdateFor(target.IsRelative(), target.IsPercentage(), ContextElement());
  Commit(SVGLengthValue::Literal(
      ConvertFromUserUnits(value, Mode(), target.Unit(), ContextElement()),
      target.Unit()));
}

float SVGLength::ValueInSpecifiedUnits() const {
  const SVGLengthValue target = Target();
  return target.IsNumeric() ? static_cast<float>(target.Number()) : 0;
}

void SVGLength::SetValueInSpecifiedUnits(
    float value,
    bindings::ExceptionState& exception_state) {
  if (ThrowIfImmutable(exception_state)) {
    return;
  }
  const SVGLengthValue target = Target();
  Commit(SVGLengthValue::Literal(
      value, target.IsNumeric() ? target.Unit() : CssUnit::kNumber));
}

std::u16string SVGLength::ValueAsString() const {
  return Target().CssText();
}

void SVGLength::SetValueAsString(const std::u16string& value,
                                 bindings::ExceptionState& exception_state) {
  if (ThrowIfImmutable(exception_state)) {
    return;
  }
  const std::optional<SVGLengthValue> parsed = SVGLengthValue::Parse(
      value,
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  if (!parsed) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The value provided ('", base::UTF16ToUTF8(value),
                      "') is invalid."}));
    return;
  }
  Commit(*parsed);
}

void SVGLength::NewValueSpecifiedUnits(
    uint16_t unit_type,
    float value_in_specified_units,
    bindings::ExceptionState& exception_state) {
  if (ThrowIfImmutable(exception_state)) {
    return;
  }
  const std::optional<CssUnit> unit = UnitOfType(unit_type);
  if (!unit) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat({"Cannot set value with unknown or invalid units (",
                      base::NumberToString(unit_type), ")."}));
    return;
  }
  Commit(SVGLengthValue::Literal(value_in_specified_units, *unit));
}

void SVGLength::ConvertToSpecifiedUnits(
    uint16_t unit_type,
    bindings::ExceptionState& exception_state) {
  if (ThrowIfImmutable(exception_state)) {
    return;
  }
  const std::optional<CssUnit> unit = UnitOfType(unit_type);
  if (!unit) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat({"Cannot convert to unknown or invalid units (",
                      base::NumberToString(unit_type), ")."}));
    return;
  }
  const SVGLengthValue target = Target();
  const bool relative = target.IsRelative() || IsRelativeUnit(*unit);
  if (target.IsUnparsed() || !IsResolvable(relative, ContextElement())) {
    ThrowUnresolvable(exception_state);
    return;
  }
  UpdateFor(relative,
            target.IsPercentage() || !target.IsNumeric() ||
                *unit == CssUnit::kPercentage,
            ContextElement());
  const float user_units = ResolveToUserUnits(target, ContextElement(), Mode());
  Commit(SVGLengthValue::Literal(
      ConvertFromUserUnits(user_units, Mode(), *unit, ContextElement()),
      *unit));
}

float UserUnitsOf(const SVGLengthValue& value,
                  const SVGElement& element,
                  SVGLengthMode mode) {
  return ResolveToUserUnits(value, &element, mode);
}

// static
SVGAnimatedLength* SVGAnimatedLength::Create(SVGElement& element,
                                             std::u16string_view attribute,
                                             SVGLengthMode mode,
                                             Initial initial,
                                             bool text_length) {
  return bindings::MakeGarbageCollected<SVGAnimatedLength>(
      element, attribute, mode, initial, text_length);
}

SVGAnimatedLength::SVGAnimatedLength(SVGElement& element,
                                     std::u16string_view attribute,
                                     SVGLengthMode mode,
                                     Initial initial,
                                     bool text_length)
    : SVGAnimatedPropertyBase(element, attribute, SVGPairHalf::kNone),
      mode_(mode),
      initial_(initial),
      text_length_(text_length),
      value_(SVGLengthValue::Literal(0, CssUnit::kNumber)) {}

SVGAnimatedLength::~SVGAnimatedLength() = default;

const bindings::WrapperTypeInfo* SVGAnimatedLength::GetWrapperTypeInfo() const {
  return &bindings::V8SVGAnimatedLength::kWrapperTypeInfo;
}

void SVGAnimatedLength::Trace(cppgc::Visitor* visitor) const {
  SVGAnimatedPropertyBase::Trace(visitor);
  visitor->Trace(base_val_);
  visitor->Trace(anim_val_);
}

SVGLength* SVGAnimatedLength::BaseVal() {
  if (text_length_) {
    // SVGAnimatedTextLength::baseVal().
    auto& element = static_cast<SVGTextContentElement&>(Element());
    if (!element.TextLengthIsSpecifiedByUser()) {
      const float text_length = element.GetComputedTextLength();
      EnsureFresh();
      value_ = SVGLengthValue::UnknownNumber(text_length);
    }
  }
  if (!base_val_) {
    base_val_ = SVGLength::CreateTearOff(*this, /*is_anim_val=*/false);
  }
  return base_val_.Get();
}

SVGLength* SVGAnimatedLength::AnimVal() {
  if (!anim_val_) {
    anim_val_ = SVGLength::CreateTearOff(*this, /*is_anim_val=*/true);
  }
  return anim_val_.Get();
}

const SVGLengthValue& SVGAnimatedLength::BaseValue() {
  EnsureFresh();
  return value_;
}

float SVGAnimatedLength::UserUnits() {
  return ResolveToUserUnits(BaseValue(), &Element(), mode_);
}

float SVGAnimatedLength::UserUnitsIn(float dimension) {
  const SVGLengthValue value = BaseValue();
  if (value.IsNumeric() && value.Unit() == CssUnit::kPercentage) {
    return ClampToCssLengthRange(value.Number() * dimension / 100);
  }
  if (value.Math() && value.Math()->HasPercentage()) {
    float result = 0;
    WithLengthResolver(Element(), [&](const CssLengthResolver& resolver) {
      result = ValueForLength(ConvertToLength(*value.Math(), resolver),
                              /*zoom=*/1, dimension);
    });
    return result;
  }
  return UserUnits();
}

void SVGAnimatedLength::SetBaseValue(const SVGLengthValue& value) {
  EnsureFresh();
  value_ = value;
  SynchronizeAttribute(value_.CssText());
}

void SVGAnimatedLength::Parse(const std::u16string* value) {
  if (value) {
    if (std::optional<SVGLengthValue> parsed = SVGLengthValue::Parse(
            *value, bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
                        ->features())) {
      value_ = *parsed;
      return;
    }
  }
  switch (initial_) {
    case Initial::kUnitlessZero:
      value_ = SVGLengthValue::Literal(0, CssUnit::kNumber);
      return;
    case Initial::kPercentMinus10:
      value_ = SVGLengthValue::Literal(-10, CssUnit::kPercentage);
      return;
    case Initial::kPercent0:
      value_ = SVGLengthValue::Literal(0, CssUnit::kPercentage);
      return;
    case Initial::kPercent50:
      value_ = SVGLengthValue::Literal(50, CssUnit::kPercentage);
      return;
    case Initial::kPercent100:
      value_ = SVGLengthValue::Literal(100, CssUnit::kPercentage);
      return;
    case Initial::kPercent120:
      value_ = SVGLengthValue::Literal(120, CssUnit::kPercentage);
      return;
    case Initial::kNumber3:
      value_ = SVGLengthValue::Literal(3, CssUnit::kNumber);
      return;
  }
}

}  // namespace mitto
