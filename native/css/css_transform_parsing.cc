// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_transform_parsing.h"

#include <optional>
#include <utility>

#include "base/memory/stack_allocated.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_text_parsing.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto::css_parsing_utils {

namespace {

// The parsers of one argument.
struct Arguments {
  STACK_ALLOCATED();

 public:
  scoped_refptr<const CssPrimitiveValue> Angle() {
    return ConsumeAngle(stream, context, local_context, UnitlessZero::kAllow);
  }
  scoped_refptr<const CssPrimitiveValue> Number(
      CssValueRange range = CssValueRange::kAll) {
    return ConsumeNumber(stream, context, local_context, range);
  }
  scoped_refptr<const CssPrimitiveValue> NumberOrPercent() {
    return ConsumeNumberOrPercent(stream, context, local_context,
                                  CssValueRange::kAll);
  }
  scoped_refptr<const CssPrimitiveValue> Length(
      CssValueRange range = CssValueRange::kAll) {
    return ConsumeLength(stream, context, local_context, range);
  }
  scoped_refptr<const CssPrimitiveValue> LengthOrPercent() {
    return ConsumeLengthOrPercent(stream, context, local_context,
                                  CssValueRange::kAll);
  }

  CssTokenStream& stream;
  const CssParserContext& context;
  CssParserLocalContext& local_context;
};

using Argument = scoped_refptr<const CssPrimitiveValue> (Arguments::*)();

// Appends `count` arguments with commas between them to `values`, and returns
// whether they are there.
bool ConsumeArguments(Arguments& args,
                      Argument consume,
                      int count,
                      CssValueList::Values& values) {
  for (int i = 0; i < count; ++i) {
    if (i > 0 && !ConsumeCommaIncludingWhitespace(args.stream)) {
      return false;
    }
    scoped_refptr<const CssValue> value = (args.*consume)();
    if (!value) {
      return false;
    }
    values.push_back(std::move(value));
  }
  return true;
}

// The same for one or two.
bool ConsumeOneOrTwoArguments(Arguments& args,
                              Argument consume,
                              CssValueList::Values& values) {
  return ConsumeArguments(args, consume, 1, values) &&
         (!ConsumeCommaIncludingWhitespace(args.stream) ||
          ConsumeArguments(args, consume, 1, values));
}

// A number of pixels without a unit, as the prefixed properties take it, or
// null where it is not known.
scoped_refptr<const CssValue> ConsumePerspectiveArgument(Arguments& args) {
  if (scoped_refptr<const CssValue> length =
          args.Length(CssValueRange::kNonNegative)) {
    return length;
  }
  if (scoped_refptr<const CssValue> none =
          ConsumeIdent<CssValueId::kNone>(args.stream)) {
    return none;
  }
  if (!args.local_context.UseAliasParsing()) {
    return nullptr;
  }
  const scoped_refptr<const CssPrimitiveValue> number =
      args.Number(CssValueRange::kNonNegative);
  const std::optional<double> pixels =
      number ? number->GetValueIfKnown() : std::nullopt;
  return pixels ? CssNumericLiteralValue::Create(*pixels, CssUnit::kPixels)
                : nullptr;
}

bool ConsumeTransformArguments(CssValueId function,
                               Arguments& args,
                               CssValueList::Values& values) {
  // What one argument alone may be. The caller looks whether more follow.
  const auto consume_one = [&](Argument consume) {
    return ConsumeArguments(args, consume, 1, values);
  };
  switch (function) {
    case CssValueId::kRotate:
    case CssValueId::kRotateX:
    case CssValueId::kRotateY:
    case CssValueId::kRotateZ:
    case CssValueId::kSkewX:
    case CssValueId::kSkewY:
      return consume_one(&Arguments::Angle);
    case CssValueId::kSkew:
      return ConsumeOneOrTwoArguments(args, &Arguments::Angle, values);
    case CssValueId::kScaleX:
    case CssValueId::kScaleY:
    case CssValueId::kScaleZ:
      return consume_one(&Arguments::NumberOrPercent);
    case CssValueId::kScale:
      return ConsumeOneOrTwoArguments(args, &Arguments::NumberOrPercent,
                                      values);
    case CssValueId::kScale3d:
      return ConsumeArguments(args, &Arguments::NumberOrPercent, 3, values);
    case CssValueId::kPerspective: {
      scoped_refptr<const CssValue> value = ConsumePerspectiveArgument(args);
      if (!value) {
        return false;
      }
      values.push_back(std::move(value));
      return true;
    }
    case CssValueId::kTranslateX:
    case CssValueId::kTranslateY:
      return consume_one(&Arguments::LengthOrPercent);
    case CssValueId::kTranslate:
      return ConsumeOneOrTwoArguments(args, &Arguments::LengthOrPercent,
                                      values);
    case CssValueId::kTranslateZ: {
      scoped_refptr<const CssValue> value = args.Length();
      if (!value) {
        return false;
      }
      values.push_back(std::move(value));
      return true;
    }
    case CssValueId::kTranslate3d: {
      if (!ConsumeArguments(args, &Arguments::LengthOrPercent, 2, values) ||
          !ConsumeCommaIncludingWhitespace(args.stream)) {
        return false;
      }
      scoped_refptr<const CssValue> z = args.Length();
      if (!z) {
        return false;
      }
      values.push_back(std::move(z));
      return true;
    }
    case CssValueId::kMatrix:
    case CssValueId::kMatrix3d:
    case CssValueId::kRotate3d: {
      const int count = function == CssValueId::kMatrix
                            ? 6
                            : (function == CssValueId::kMatrix3d ? 16 : 3);
      for (int i = 0; i < count; ++i) {
        if (i > 0 && !ConsumeCommaIncludingWhitespace(args.stream)) {
          return false;
        }
        scoped_refptr<const CssValue> number = args.Number();
        if (!number) {
          return false;
        }
        values.push_back(std::move(number));
      }
      return function != CssValueId::kRotate3d ||
             (ConsumeCommaIncludingWhitespace(args.stream) &&
              consume_one(&Arguments::Angle));
    }
    default:
      return false;
  }
}

// The number, percentage, angle or length of a filter, or null.
scoped_refptr<const CssValue> ConsumeFilterArgument(
    CssValueId function,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (function) {
    case CssValueId::kDropShadow:
      return ConsumeSingleShadow(stream, context, local_context,
                                 AllowInsetAndSpread::kForbid);
    case CssValueId::kHueRotate:
      return ConsumeAngle(stream, context, local_context, UnitlessZero::kAllow);
    case CssValueId::kBlur:
      return ConsumeLength(stream,
                           *context.WithMode(CssParserMode::kHtmlStandardMode),
                           local_context, CssValueRange::kNonNegative);
    default:
      break;
  }
  scoped_refptr<const CssPrimitiveValue> value = ConsumePercent(
      stream, context, local_context, CssValueRange::kNonNegative);
  if (!value) {
    value = ConsumeNumber(stream, context, local_context,
                          CssValueRange::kNonNegative);
  }
  // Those of which there is no more than all of it.
  if (function != CssValueId::kGrayscale && function != CssValueId::kInvert &&
      function != CssValueId::kOpacity && function != CssValueId::kSepia) {
    return value;
  }
  const auto* const literal = DynamicTo<CssNumericLiteralValue>(value.get());
  if (!literal) {
    return value;
  }
  const double max = literal->IsPercentage() ? 100 : 1;
  return literal->ClampedDoubleValue() > max
             ? CssNumericLiteralValue::Create(max, literal->IsPercentage()
                                                       ? CssUnit::kPercentage
                                                       : CssUnit::kNumber)
             : value;
}

bool IsFilterFunction(CssValueId function) {
  switch (function) {
    case CssValueId::kBlur:
    case CssValueId::kBrightness:
    case CssValueId::kContrast:
    case CssValueId::kDropShadow:
    case CssValueId::kGrayscale:
    case CssValueId::kHueRotate:
    case CssValueId::kInvert:
    case CssValueId::kOpacity:
    case CssValueId::kSaturate:
    case CssValueId::kSepia:
      return true;
    default:
      return false;
  }
}

scoped_refptr<const CssValue> ConsumeFilterFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssValueId function = stream.Peek().FunctionId();
  if (!IsFilterFunction(function)) {
    return nullptr;
  }
  CssParserLocalContext::FunctionLocalContext function_context(function,
                                                               local_context);
  CssValueList::Values values;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    // All but drop-shadow() may be empty.
    if (function == CssValueId::kDropShadow || !stream.AtEnd()) {
      scoped_refptr<const CssValue> value =
          ConsumeFilterArgument(function, stream, context, local_context);
      if (!value) {
        return nullptr;
      }
      values.push_back(std::move(value));
    }
    if (!guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssFunctionValue>(
      function, CssValueList::Separator::kComma, std::move(values));
}

}  // namespace

scoped_refptr<const CssValue> ConsumeTransformValue(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssValueId function = stream.Peek().FunctionId();
  if (function == CssValueId::kInvalid) {
    return nullptr;
  }
  CssParserLocalContext::FunctionLocalContext function_context(function,
                                                               local_context);
  CssValueList::Values values;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    Arguments args = {stream, context, local_context};
    if (!ConsumeTransformArguments(function, args, values) ||
        !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssFunctionValue>(
      function, CssValueList::Separator::kComma, std::move(values));
}

scoped_refptr<const CssValue> ConsumeTransformList(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  CssValueList::Values values;
  while (scoped_refptr<const CssValue> value =
             ConsumeTransformValue(stream, context, local_context)) {
    values.push_back(std::move(value));
  }
  return values.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kSpace, std::move(values));
}

scoped_refptr<const CssAxisValue> ConsumeAxis(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (const scoped_refptr<const CssIdentifierValue> name =
          ConsumeIdent<CssValueId::kX, CssValueId::kY, CssValueId::kZ>(
              stream)) {
    return base::MakeRefCounted<CssAxisValue>(name->value_id());
  }
  CssAxisValue::Vector vector;
  for (scoped_refptr<const CssPrimitiveValue>& number : vector) {
    number = ConsumeNumber(stream, context, local_context, CssValueRange::kAll);
    if (!number) {
      return nullptr;
    }
  }
  return base::MakeRefCounted<CssAxisValue>(std::move(vector));
}

scoped_refptr<const CssValue> ConsumeFilterFunctionList(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  CssValueList::Values values;
  while (!stream.AtEnd()) {
    scoped_refptr<const CssValue> value;
    if (scoped_refptr<const CssUriValue> url = ConsumeUrl(stream, context)) {
      if (!url->UrlData().IsLocal()) {
        // The document of the filter loads as an image does.
        context.DidNameImage();
      }
      value = std::move(url);
    } else {
      value = ConsumeFilterFunction(stream, context, local_context);
    }
    if (!value) {
      break;
    }
    values.push_back(std::move(value));
  }
  return values.empty()
             ? nullptr
             : base::MakeRefCounted<CssValueList>(
                   CssValueList::Separator::kSpace, std::move(values));
}

}  // namespace mitto::css_parsing_utils
