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

#include "mitto/css/css_random_key.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

namespace {

// Where a random() stands: the function that it is in and its property, with
// the place among the random() values of the property's value unless all of
// them share one. Where each element has its own value, each call of the
// function has one too.
std::u16string PropertyIdent(const CssParserLocalContext& local_context,
                             bool is_element_scoped,
                             bool with_index) {
  std::u16string result = base::StrCat(
      {u"ua-",
       is_element_scoped ? local_context.CustomFunctionNameAndInvocation()
                         : local_context.CustomFunctionName(),
       local_context.PropertyName()});
  if (with_index) {
    result += u'-';
    result += base::NumberToString16(local_context.CurrentRandomValueIndex());
  }
  return result;
}

}  // namespace

// static
scoped_refptr<const CssRandomKey> CssRandomKey::Consume(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().type != CssTokenType::kIdent) {
    return nullptr;
  }

  // Blink tells the keywords apart by case, but for auto.
  if (stream.Peek().value == u"fixed") {
    const CssTokenStream::State savepoint = stream.Save();
    stream.ConsumeIncludingWhitespace();
    scoped_refptr<const CssPrimitiveValue> fixed =
        css_parsing_utils::ConsumeNumber(stream, context, local_context,
                                         CssValueRange::kAll);
    if (!fixed) {
      stream.Restore(savepoint);
      return nullptr;
    }
    if (const auto* literal = DynamicTo<CssNumericLiteralValue>(fixed.get())) {
      const double value = literal->DoubleValue();
      if (value < 0.0 || value > 1.0) {
        stream.Restore(savepoint);
        return nullptr;
      }
      if (value == 1.0) {
        fixed = CssNumericLiteralValue::Create(std::nextafter(1.0f, 0.0f),
                                               CssUnit::kNumber);
      }
    }
    return base::MakeRefCounted<CssRandomKey>(std::move(fixed));
  }

  if (stream.Peek().Id() == CssValueId::kAuto) {
    stream.ConsumeIncludingWhitespace();
    return Auto(local_context);
  }

  std::u16string ident;
  std::u16string ua_ident;
  bool is_element_scoped = false;
  bool is_property_scoped = false;
  bool is_property_index_scoped = false;
  while (!stream.AtEnd() && stream.Peek().type == CssTokenType::kIdent) {
    const std::u16string& value = stream.Peek().value;
    if (ident.empty() && value.starts_with(u"--")) {
      ident = stream.ConsumeIncludingWhitespace().value;
      continue;
    }
    if (!is_element_scoped && value == u"element-scoped") {
      is_element_scoped = true;
      stream.ConsumeIncludingWhitespace();
      continue;
    }
    if (!is_property_scoped && !is_property_index_scoped && ua_ident.empty()) {
      if (value == u"property-scoped" || value == u"property-index-scoped") {
        (value == u"property-scoped" ? is_property_scoped
                                     : is_property_index_scoped) = true;
        stream.ConsumeIncludingWhitespace();
        continue;
      }
      if (value.starts_with(u"ua-")) {
        ua_ident = stream.ConsumeIncludingWhitespace().value;
        continue;
      }
    }
    break;
  }
  if (ident.empty() && !is_element_scoped && ua_ident.empty() &&
      !is_property_scoped && !is_property_index_scoped) {
    return nullptr;
  }
  if (is_property_scoped || is_property_index_scoped) {
    ua_ident = PropertyIdent(local_context, is_element_scoped,
                             is_property_index_scoped);
  } else if (is_element_scoped) {
    const std::u16string function =
        local_context.CustomFunctionNameAndInvocation();
    if (!function.empty()) {
      ua_ident = (ua_ident.empty() ? u"ua-" : ua_ident) + function;
    }
  }
  return base::MakeRefCounted<CssRandomKey>(std::move(ident), is_element_scoped,
                                            std::move(ua_ident));
}

// static
scoped_refptr<const CssRandomKey> CssRandomKey::Auto(
    const CssParserLocalContext& local_context) {
  return base::MakeRefCounted<CssRandomKey>(
      std::u16string(), /*is_element_scoped=*/true,
      PropertyIdent(local_context, /*is_element_scoped=*/true,
                    /*with_index=*/true));
}

CssRandomKey::CssRandomKey(scoped_refptr<const CssPrimitiveValue> fixed)
    : fixed_(std::move(fixed)) {}

CssRandomKey::CssRandomKey(std::u16string ident,
                           bool is_element_scoped,
                           std::u16string ua_ident)
    : ident_(std::move(ident)),
      ua_ident_(std::move(ua_ident)),
      is_element_scoped_(is_element_scoped) {}

CssRandomKey::~CssRandomKey() = default;

bool CssRandomKey::operator==(const CssRandomKey& other) const {
  return CssValuesEquivalent(fixed_.get(), other.fixed_.get()) &&
         ident_ == other.ident_ && ua_ident_ == other.ua_ident_ &&
         is_element_scoped_ == other.is_element_scoped_;
}

std::u16string CssRandomKey::CssText() const {
  if (fixed_) {
    return u"fixed " + fixed_->CssText();
  }
  std::u16string result;
  const auto append = [&](std::u16string_view part) {
    if (!result.empty()) {
      result += u' ';
    }
    result += part;
  };
  const auto append_ident = [&](std::u16string_view ident) {
    if (!ident.empty()) {
      std::u16string text;
      SerializeIdentifier(ident, text);
      append(text);
    }
  };
  append_ident(ident_);
  if (is_element_scoped_) {
    append(u"element-scoped");
  }
  append_ident(ua_ident_);
  return result;
}

std::optional<double> CssRandomKey::BaseValue(
    const CssLengthResolver* resolver) const {
  if (!fixed_) {
    return resolver ? resolver->RandomBaseValue(*this) : std::nullopt;
  }
  const std::optional<double> fixed =
      resolver ? fixed_->ComputeValueInCanonicalUnit(*resolver)
               : fixed_->GetValueIfKnown();
  if (!fixed) {
    return std::nullopt;
  }
  const double value = std::clamp(*fixed, 0.0, 1.0);
  return value == 1.0 ? std::nextafter(1.0f, 0.0f) : value;
}

}  // namespace mitto
