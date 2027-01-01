// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The base of every value of the CSS Typed OM.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_style_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_style_value.cc

#ifndef MITTO_DOM_CSSOM_CSS_STYLE_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_STYLE_VALUE_H_

#include <stdint.h>

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// https://drafts.css-houdini.org/css-typed-om-1/#stylevalue-objects
class CSSStyleValue : public bindings::ScriptWrappable {
 public:
  // Numeric values are the ones from kUnit to kClamp.
  enum class Kind {
    kUnparsed,
    kKeyword,
    kUnit,
    kSum,
    kProduct,
    kNegate,
    kInvert,
    kMin,
    kMax,
    kClamp,
    kTransform,
    kPosition,
    kImage,
    kUnsupported,
  };

  ~CSSStyleValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  Kind GetKind() const { return kind_; }
  bool IsNumericValue() const {
    return GetKind() >= Kind::kUnit && GetKind() <= Kind::kClamp;
  }

  // The value as a declaration holds it, or null for one that CSS has no text
  // for, such as a sum that no calc() can hold.
  virtual scoped_refptr<const CssValue> ToCssValue() const = 0;

  // The same for a declaration of `property`.
  virtual scoped_refptr<const CssValue> ToCssValueForProperty(
      CssPropertyId property) const;

  // The members of the interface.
  static CSSStyleValue* Parse(const std::u16string& property,
                              const std::u16string& css_text,
                              bindings::ExceptionState& exception_state);
  static HeapValueVector<cppgc::Member<CSSStyleValue>> ParseAll(
      const std::u16string& property,
      const std::u16string& css_text,
      bindings::ExceptionState& exception_state);
  // https://drafts.css-houdini.org/css-typed-om-1/#stylevalue-serialization
  virtual std::u16string ToString() const;

 protected:
  explicit CSSStyleValue(Kind kind);

  // For a write past the end of a value that is a list of `size` items.
  static void ThrowIndexOutsideRange(uint32_t index,
                                     uint32_t size,
                                     bindings::ExceptionState& exception_state);

 private:
  const Kind kind_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_STYLE_VALUE_H_
