// Copyright 2014 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008, 2009 Apple Inc. All rights reserved.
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
// The values that only the properties of text, shadows, lists and counters
// have.
//
// Upstream: third_party/blink/renderer/core/css/css_counter_value.h
// Upstream: third_party/blink/renderer/core/css/css_dynamic_range_limit_mix_value.h
// Upstream: third_party/blink/renderer/core/css/css_shadow_value.h
// Upstream: third_party/blink/renderer/core/css/css_symbols_value.h

#ifndef MITTO_CSS_CSS_TEXT_VALUES_H_
#define MITTO_CSS_CSS_TEXT_VALUES_H_

#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

// One shadow of text-shadow or box-shadow.
class CssShadowValue final : public CssValue {
 public:
  struct Parts {
    scoped_refptr<const CssPrimitiveValue> x;
    scoped_refptr<const CssPrimitiveValue> y;
    // Null for the others that are not there. `style` is `inset`.
    scoped_refptr<const CssPrimitiveValue> blur;
    scoped_refptr<const CssPrimitiveValue> spread;
    scoped_refptr<const CssIdentifierValue> style;
    scoped_refptr<const CssValue> color;
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kShadow;
  }

  explicit CssShadowValue(Parts parts);

  const CssPrimitiveValue& X() const { return *parts_.x; }
  const CssPrimitiveValue& Y() const { return *parts_.y; }
  const CssPrimitiveValue* Blur() const { return parts_.blur.get(); }
  const CssPrimitiveValue* Spread() const { return parts_.spread.get(); }
  const CssIdentifierValue* Style() const { return parts_.style.get(); }
  const CssValue* ShadowColor() const { return parts_.color.get(); }

  std::u16string CssText() const override;

 private:
  ~CssShadowValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const Parts parts_;
};

// One counter of counter-increment, counter-reset or counter-set. Blink also
// has reversed() here, which Chrome leaves off.
class CssCounterValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kCounter;
  }

  CssCounterValue(scoped_refptr<const CssCustomIdentValue> identifier,
                  scoped_refptr<const CssPrimitiveValue> value);

  const CssCustomIdentValue& Identifier() const { return *identifier_; }
  // The property's default for a counter that is written without a number.
  const CssPrimitiveValue& Value() const { return *value_; }

  std::u16string CssText() const override;

 private:
  ~CssCounterValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssCustomIdentValue> identifier_;
  const scoped_refptr<const CssPrimitiveValue> value_;
};

// https://drafts.csswg.org/css-counter-styles-3/#symbols-function
class CssSymbolsValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kSymbols;
  }

  // `system` is `symbolic` where none is written, and `symbols` are strings.
  CssSymbolsValue(CssValueId system, scoped_refptr<const CssValueList> symbols);

  CssValueId System() const { return system_; }
  const CssValueList& Symbols() const { return *symbols_; }

  std::u16string CssText() const override;

 private:
  ~CssSymbolsValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId system_;
  const scoped_refptr<const CssValueList> symbols_;
};

// https://drafts.csswg.org/css-color-hdr/#dynamic-range-limit-mix
class CssDynamicRangeLimitMixValue final : public CssValue {
 public:
  struct Part {
    scoped_refptr<const CssValue> limit;
    scoped_refptr<const CssPrimitiveValue> percentage;
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kDynamicRangeLimitMix;
  }

  explicit CssDynamicRangeLimitMixValue(std::vector<Part> parts);

  const std::vector<Part>& Parts() const { return parts_; }

  std::u16string CssText() const override;

 private:
  ~CssDynamicRangeLimitMixValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::vector<Part> parts_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_TEXT_VALUES_H_
