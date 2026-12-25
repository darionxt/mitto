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

#include "mitto/css/css_anchor_query.h"

#include <utility>

#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_value_clamping.h"

namespace mitto {

CssAnchorQuery::CssAnchorQuery(Type type,
                               scoped_refptr<const CssValue> anchor_specifier,
                               scoped_refptr<const CssValue> value,
                               scoped_refptr<const CssPrimitiveValue> fallback)
    : type(type),
      anchor_specifier(std::move(anchor_specifier)),
      value(std::move(value)),
      fallback(std::move(fallback)) {}

CssAnchorQuery::~CssAnchorQuery() = default;

bool CssAnchorQuery::operator==(const CssAnchorQuery& other) const {
  return type == other.type &&
         CssValuesEquivalent(anchor_specifier.get(),
                             other.anchor_specifier.get()) &&
         CssValuesEquivalent(value.get(), other.value.get()) &&
         CssValuesEquivalent(fallback.get(), other.fallback.get());
}

// The query itself gives a length, so only the fallback can make it anything
// else, such as that of anchor(--a top, 10%), which is a length or a
// percentage, and no one knows which before layout.
CssCalcCategory CssAnchorQuery::Category() const {
  return !fallback || fallback->IsLength() ? CssCalcCategory::kLength
                                           : CssCalcCategory::kLengthFunction;
}

std::u16string CssAnchorQuery::CssText() const {
  std::u16string result = type == Type::kAnchor ? u"anchor(" : u"anchor-size(";
  if (anchor_specifier) {
    result += anchor_specifier->CssText();
    if (value) {
      result += u' ';
    }
  }
  if (value) {
    result += value->CssText();
  }
  if (fallback) {
    if (anchor_specifier || value) {
      result += u", ";
    }
    result += fallback->CssText();
  }
  result += u')';
  return result;
}

std::optional<double> CssAnchorQuery::Evaluate(
    const CssLengthResolver& resolver) const {
  // How far along the anchor the side is can depend on the element too.
  const auto* const percentage = DynamicTo<CssPrimitiveValue>(value.get());
  return resolver.EvaluateAnchor(
      *this, percentage ? ClampToFloat(
                              percentage->ComputeValueInCanonicalUnit(resolver))
                        : 0);
}

}  // namespace mitto
