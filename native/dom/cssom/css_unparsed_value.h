// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSUnparsedValue: a value as text, with the var() references in it apart.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_unparsed_value.h
// Upstream: third_party/blink/renderer/core/css/cssom/css_unparsed_value.cc

#ifndef MITTO_DOM_CSSOM_CSS_UNPARSED_VALUE_H_
#define MITTO_DOM_CSSOM_CSS_UNPARSED_VALUE_H_

#include <stdint.h>

#include <string>
#include <variant>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "mitto/dom/heap_vector.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"

namespace v8 {
class Value;
}  // namespace v8

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSVariableReferenceValue;
class CssVariableData;

// https://drafts.css-houdini.org/css-typed-om-1/#typedefdef-cssunparsedsegment
using CSSUnparsedSegment =
    std::variant<std::u16string, CSSVariableReferenceValue*>;

// https://drafts.css-houdini.org/css-typed-om-1/#cssunparsedvalue
class CSSUnparsedValue final : public CSSStyleValue {
 public:
  // The constructor of the interface.
  static CSSUnparsedValue* Create(
      const std::vector<CSSUnparsedSegment>& segments);

  // The text of `data`, cut at each var().
  static CSSUnparsedValue* FromCssVariableData(const CssVariableData& data);

  static const CSSUnparsedValue* From(const CSSStyleValue& value);

  CSSUnparsedValue();
  ~CSSUnparsedValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // CSSStyleValue:
  scoped_refptr<const CssValue> ToCssValue() const override;

  // Only while script has not seen the value.
  void Append(const CSSUnparsedSegment& segment);

  // Whether a declaration may hold the text.
  bool IsValidDeclarationValue() const;

  // The members of the interface.
  uint32_t Length() const;
  v8::Local<v8::Value> AnonymousIndexedGetter(
      uint32_t index,
      bindings::ExceptionState& exception_state) const;
  void AnonymousIndexedSetter(uint32_t index,
                              const CSSUnparsedSegment& segment,
                              bindings::ExceptionState& exception_state);
  std::u16string ToString() const override;

 private:
  // A text, or a reference if it has one.
  class Segment final : public cppgc::GarbageCollected<Segment> {
   public:
    explicit Segment(const CSSUnparsedSegment& segment);
    ~Segment();

    void Trace(cppgc::Visitor* visitor) const;

    const std::u16string& text() const { return text_; }
    CSSVariableReferenceValue* reference() const { return reference_.Get(); }

   private:
    const std::u16string text_;
    const cppgc::Member<CSSVariableReferenceValue> reference_;
  };

  // Appends the segments with an empty comment between each two, or returns
  // false for a value that is one of its own fallbacks. `values_on_stack` are
  // those that this one is a fallback in.
  bool AppendSegments(
      absl::flat_hash_set<const CSSUnparsedValue*>& values_on_stack,
      std::u16string& text) const;

  HeapVector<Segment> segments_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_CSS_UNPARSED_VALUE_H_
