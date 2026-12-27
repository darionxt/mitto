// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Copyright (C) 2011 Andreas Kling (kling@webkit.org)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// A value of a CSS property as Blink's parser leaves it, before any style is
// computed: a tree of small classes, one per kind of value, each of which
// writes itself back as CSSOM does.
//
// Values do not change once a parser has built them, so declarations share
// them. They belong to the thread that parsed them, and nothing here keeps a
// pool of common ones, as a worker parses too.
//
// Upstream: third_party/blink/renderer/core/css/css_value.h
// Upstream: third_party/blink/renderer/core/css/css_value.cc

#ifndef MITTO_CSS_CSS_VALUE_H_
#define MITTO_CSS_CSS_VALUE_H_

#include <stdint.h>

#include <string>
#include <vector>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"

namespace mitto {

class CssValue : public base::RefCounted<CssValue> {
 public:
  // Blink's CSSValue::ClassType, as far as mitto has the classes. The order of
  // the groups below matters to the Is...() of their base classes.
  enum class Type : uint8_t {
    // CssPrimitiveValue.
    kNumericLiteral,
    kMathFunction,

    kIdentifier,
    kCustomIdent,
    kString,
    kUri,
    kFontFamily,
    kFontFaceSrc,
    kUnicodeRange,
    kValuePair,
    kQuad,
    kBorderImageSlice,
    kRatio,
    kSuperellipse,
    kShadow,
    kScopedKeyword,
    kContentDistribution,

    // <position> is a kValuePair.
    kCircle,
    kEllipse,
    kPolygon,
    kRectangle,
    kPath,
    kShape,
    kRay,
    kAxis,

    // An image that is a url() is a kUri.
    // CssGradientValue.
    kLinearGradient,
    kRadialGradient,
    kConicGradient,
    kDeprecatedGradient,
    kColorImage,
    kCrossfade,
    kPaint,
    kImageSet,
    kImageSetOption,
    kCursorImage,
    kReflect,
    kRepeatStyle,

    kLinearTimingFunction,
    kCubicBezierTimingFunction,
    kStepsTimingFunction,
    kScroll,
    kView,
    kTriggerAttachment,

    kRepeat,
    kGridTemplateAreas,

    kFontFeature,
    kFontVariation,
    kFontStyleRange,
    kAlternate,
    kPaletteMix,
    kPendingSystemFont,
    kCounter,
    kCounterContent,
    kSymbols,
    kDynamicRangeLimitMix,

    kColor,
    kUnresolvedColor,
    kRelativeColor,
    kAlphaColor,
    kColorMix,
    kContrastColor,
    kLightDarkPair,

    // inherit, initial, unset, revert, revert-layer and revert-rule.
    kCssWideKeyword,
    // What a tactic of position-try-fallbacks sets.
    kFlipRevert,

    kUnparsedDeclaration,
    kPendingSubstitution,

    // CssInvalidVariableValue.
    kInvalidVariable,
    kCyclicVariable,

    // CssValueList.
    kValueList,
    kFunction,
    kGridLineNames,
    kGridAutoRepeat,
    kGridIntegerRepeat,
  };

  CssValue(const CssValue&) = delete;
  CssValue& operator=(const CssValue&) = delete;

  Type type() const { return type_; }

  bool IsCssWideKeyword() const { return type_ == Type::kCssWideKeyword; }

  // As CSSOM serializes it.
  virtual std::u16string CssText() const = 0;
  // Whether the value is the same whatever the element:
  // https://drafts.css-houdini.org/css-properties-values-api-1/#computationally-independent
  virtual bool IsComputationallyIndependent() const;

  bool operator==(const CssValue& other) const;

 protected:
  friend class base::RefCounted<CssValue>;

  explicit CssValue(Type type);
  virtual ~CssValue();

  // Whether `other`, which is of the same type, is equal.
  virtual bool EqualsSameType(const CssValue& other) const = 0;

 private:
  const Type type_;
};

// Whether a value is a `T`, and the value as one. Each class says what it
// covers in a static Is().
template <typename T>
bool IsA(const CssValue& value) {
  return T::Is(value);
}

template <typename T>
const T& To(const CssValue& value) {
  CHECK(T::Is(value));
  return static_cast<const T&>(value);
}

// Null if `value` is null or no `T`.
template <typename T>
const T* DynamicTo(const CssValue* value) {
  return value && T::Is(*value) ? static_cast<const T*>(value) : nullptr;
}

template <typename T>
const T* DynamicTo(const scoped_refptr<const CssValue>& value) {
  return DynamicTo<T>(value.get());
}

// Whether both are null, or neither is and they are equal.
bool CssValuesEquivalent(const CssValue* a, const CssValue* b);
bool CssValuesEquivalent(const std::vector<scoped_refptr<const CssValue>>& a,
                         const std::vector<scoped_refptr<const CssValue>>& b);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_VALUE_H_
