// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_unparsed_value.h"

#include <algorithm>

#include "base/memory/ref_counted.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_unparsed_value.h"
#include "mitto/bindings/v8_css_variable_reference_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/dom/cssom/css_variable_reference_value.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value.h"

namespace mitto {

// static
CSSUnparsedValue* CSSUnparsedValue::Create(
    const std::vector<CSSUnparsedSegment>& segments) {
  auto* const value = bindings::MakeGarbageCollected<CSSUnparsedValue>();
  for (const CSSUnparsedSegment& segment : segments) {
    value->Append(segment);
  }
  return value;
}

CSSUnparsedValue::CSSUnparsedValue() : CSSStyleValue(Kind::kUnparsed) {}

CSSUnparsedValue::~CSSUnparsedValue() = default;

const bindings::WrapperTypeInfo* CSSUnparsedValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSUnparsedValue::kWrapperTypeInfo;
}

void CSSUnparsedValue::Trace(cppgc::Visitor* visitor) const {
  CSSStyleValue::Trace(visitor);
  segments_.Trace(visitor);
}

scoped_refptr<const CssValue> CSSUnparsedValue::ToCssValue() const {
  return base::MakeRefCounted<CssUnparsedDeclarationValue>(
      CssVariableData::Create(ToString(), /*is_animation_tainted=*/false,
                              /*is_attr_tainted=*/false,
                              /*has_references=*/false),
      /*context=*/nullptr);
}

uint32_t CSSUnparsedValue::Length() const {
  return static_cast<uint32_t>(segments_.size());
}

v8::Local<v8::Value> CSSUnparsedValue::AnonymousIndexedGetter(
    uint32_t index,
    bindings::ExceptionState& exception_state) const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const Segment& segment = *segments_[index];
  return segment.reference()
             ? bindings::ToV8(isolate, segment.reference())
             : bindings::ToV8String(isolate, segment.text()).As<v8::Value>();
}

void CSSUnparsedValue::AnonymousIndexedSetter(
    uint32_t index,
    const CSSUnparsedSegment& segment,
    bindings::ExceptionState& exception_state) {
  if (index > segments_.size()) {
    ThrowIndexOutsideRange(index, Length(), exception_state);
  } else if (index == segments_.size()) {
    Append(segment);
  } else {
    segments_.set(index, bindings::MakeGarbageCollected<Segment>(segment));
  }
}

std::u16string CSSUnparsedValue::ToString() const {
  std::u16string segments;
  std::vector<const CSSUnparsedValue*> values_on_stack;
  std::u16string text;
  if (!AppendSegments(values_on_stack, segments)) {
    return text;
  }
  // Only the comments that keep two tokens apart stay, which the specification
  // does not have: https://github.com/w3c/css-houdini-drafts/issues/1021
  CssTokenStream stream(segments);
  CssToken previous;
  while (stream.Peek().type != CssTokenType::kEndOfFile) {
    if (NeedsCommentBetween(previous, stream.Peek())) {
      text += u"/**/";
    }
    previous = stream.ConsumeRaw();
    SerializeToken(previous, text);
  }
  return text;
}

CSSUnparsedValue::Segment::Segment(const CSSUnparsedSegment& segment)
    : text_(std::holds_alternative<std::u16string>(segment)
                ? std::get<std::u16string>(segment)
                : std::u16string()),
      reference_(std::holds_alternative<CSSVariableReferenceValue*>(segment)
                     ? std::get<CSSVariableReferenceValue*>(segment)
                     : nullptr) {}

CSSUnparsedValue::Segment::~Segment() = default;

void CSSUnparsedValue::Segment::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(reference_);
}

void CSSUnparsedValue::Append(const CSSUnparsedSegment& segment) {
  segments_.push_back(bindings::MakeGarbageCollected<Segment>(segment));
}

bool CSSUnparsedValue::AppendSegments(
    std::vector<const CSSUnparsedValue*>& values_on_stack,
    std::u16string& text) const {
  if (std::ranges::contains(values_on_stack, this)) {
    return false;
  }
  values_on_stack.push_back(this);
  for (size_t i = 0; i < segments_.size(); ++i) {
    if (i) {
      text += u"/**/";
    }
    const Segment& segment = *segments_[i];
    if (!segment.reference()) {
      text += segment.text();
      continue;
    }
    text += u"var(";
    SerializeIdentifier(segment.reference()->Variable(), text);
    if (const CSSUnparsedValue* const fallback =
            segment.reference()->Fallback()) {
      text += u",";
      if (!fallback->AppendSegments(values_on_stack, text)) {
        return false;
      }
    }
    text += u")";
  }
  values_on_stack.pop_back();
  return true;
}

}  // namespace mitto
