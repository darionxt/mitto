// Copyright 2014 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2009 Apple Computer, Inc.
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
// Upstream: third_party/blink/renderer/core/css/css_counter_value.cc
// Upstream: third_party/blink/renderer/core/css/css_dynamic_range_limit_mix_value.cc
// Upstream: third_party/blink/renderer/core/css/css_shadow_value.cc
// Upstream: third_party/blink/renderer/core/css/css_symbols_value.cc

#include "mitto/css/css_text_values.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssShadowValue::CssShadowValue(Parts parts)
    : CssValue(Type::kShadow), parts_(std::move(parts)) {
  DCHECK(parts_.x);
  DCHECK(parts_.y);
}

CssShadowValue::~CssShadowValue() = default;

std::u16string CssShadowValue::CssText() const {
  std::u16string text;
  for (const CssValue* value :
       {ShadowColor(), static_cast<const CssValue*>(&X()),
        static_cast<const CssValue*>(&Y()),
        static_cast<const CssValue*>(Blur()),
        static_cast<const CssValue*>(Spread()),
        static_cast<const CssValue*>(Style())}) {
    if (value) {
      base::StrAppend(&text, {text.empty() ? u"" : u" ", value->CssText()});
    }
  }
  return text;
}

bool CssShadowValue::EqualsSameType(const CssValue& other) const {
  const auto& shadow = To<CssShadowValue>(other);
  return CssValuesEquivalent(ShadowColor(), shadow.ShadowColor()) &&
         X() == shadow.X() && Y() == shadow.Y() &&
         CssValuesEquivalent(Blur(), shadow.Blur()) &&
         CssValuesEquivalent(Spread(), shadow.Spread()) &&
         CssValuesEquivalent(Style(), shadow.Style());
}

CssCounterValue::CssCounterValue(
    scoped_refptr<const CssCustomIdentValue> identifier,
    scoped_refptr<const CssPrimitiveValue> value)
    : CssValue(Type::kCounter),
      identifier_(std::move(identifier)),
      value_(std::move(value)) {
  DCHECK(identifier_);
  DCHECK(value_);
}

CssCounterValue::~CssCounterValue() = default;

std::u16string CssCounterValue::CssText() const {
  return base::StrCat({identifier_->CssText(), u" ", value_->CssText()});
}

bool CssCounterValue::EqualsSameType(const CssValue& other) const {
  // As in Blink, which does not look into the two, so that setting a property
  // to the counters it has counts as a change.
  const auto& counter = To<CssCounterValue>(other);
  return identifier_ == counter.identifier_ && value_ == counter.value_;
}

CssSymbolsValue::CssSymbolsValue(CssValueId system,
                                 scoped_refptr<const CssValueList> symbols)
    : CssValue(Type::kSymbols), system_(system), symbols_(std::move(symbols)) {
  DCHECK(symbols_);
}

CssSymbolsValue::~CssSymbolsValue() = default;

std::u16string CssSymbolsValue::CssText() const {
  const std::u16string system =
      system_ == CssValueId::kSymbolic
          ? std::u16string()
          : base::ASCIIToUTF16(CssValueName(system_)) + u" ";
  return base::StrCat({u"symbols(", system, symbols_->CssText(), u")"});
}

bool CssSymbolsValue::EqualsSameType(const CssValue& other) const {
  const auto& symbols = To<CssSymbolsValue>(other);
  return system_ == symbols.system_ && *symbols_ == *symbols.symbols_;
}

CssDynamicRangeLimitMixValue::CssDynamicRangeLimitMixValue(
    std::vector<Part> parts)
    : CssValue(Type::kDynamicRangeLimitMix), parts_(std::move(parts)) {
  DCHECK(!parts_.empty());
}

CssDynamicRangeLimitMixValue::~CssDynamicRangeLimitMixValue() = default;

std::u16string CssDynamicRangeLimitMixValue::CssText() const {
  std::u16string result = u"dynamic-range-limit-mix(";
  std::u16string_view separator;
  for (const Part& part : parts_) {
    base::StrAppend(&result, {separator, part.limit->CssText(), u" ",
                              part.percentage->CssText()});
    separator = u", ";
  }
  return result + u")";
}

bool CssDynamicRangeLimitMixValue::EqualsSameType(const CssValue& other) const {
  return std::ranges::equal(
      parts_, To<CssDynamicRangeLimitMixValue>(other).parts_,
      [](const Part& a, const Part& b) {
        return *a.limit == *b.limit && *a.percentage == *b.percentage;
      });
}

}  // namespace mitto
