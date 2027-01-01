// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_unparsed_value.h"

#include "base/memory/ref_counted.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_unparsed_value.h"
#include "mitto/bindings/v8_css_variable_reference_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/dom/cssom/css_variable_reference_value.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// The value of the tokens up to the end of the block that the stream is in. As
// Blink's ParserTokenStreamToTokens().
CSSUnparsedValue* FromTokens(CssTokenStream& stream) {
  auto* const value = bindings::MakeGarbageCollected<CSSUnparsedValue>();
  std::u16string text;
  const auto end_text = [&] {
    if (!text.empty()) {
      value->Append(std::exchange(text, {}));
    }
  };
  int nesting_level = 0;
  while (stream.Peek().type != CssTokenType::kEndOfFile) {
    const CssToken& token = stream.Peek();
    if (token.FunctionId() == CssValueId::kVar ||
        token.FunctionId() == CssValueId::kEnv) {
      end_text();
      const CssTokenStream::BlockGuard guard(stream);
      stream.ConsumeWhitespace();
      std::u16string name;
      if (stream.Peek().type == CssTokenType::kIdent) {
        name = stream.Consume().value;
      }
      stream.ConsumeWhitespace();
      if (stream.Peek().type == CssTokenType::kComma) {
        stream.Consume();
      }
      CSSUnparsedValue* const fallback = FromTokens(stream);
      if (!name.starts_with(u"--")) {
        // An env() names no custom property. Blink drops it with all that
        // follows.
        break;
      }
      value->Append(bindings::MakeGarbageCollected<CSSVariableReferenceValue>(
          std::move(name), fallback->Length() ? fallback : nullptr));
      continue;
    }
    if (token.block_type == CssBlockType::kBlockStart) {
      ++nesting_level;
    } else if (token.block_type == CssBlockType::kBlockEnd &&
               --nesting_level < 0) {
      break;
    }
    SerializeToken(stream.ConsumeRaw(), text);
  }
  end_text();
  return value;
}

}  // namespace

// static
CSSUnparsedValue* CSSUnparsedValue::Create(
    const std::vector<CSSUnparsedSegment>& segments) {
  auto* const value = bindings::MakeGarbageCollected<CSSUnparsedValue>();
  for (const CSSUnparsedSegment& segment : segments) {
    value->Append(segment);
  }
  return value;
}

// static
CSSUnparsedValue* CSSUnparsedValue::FromCssVariableData(
    const CssVariableData& data) {
  CssTokenStream stream(data.OriginalText());
  return FromTokens(stream);
}

// static
const CSSUnparsedValue* CSSUnparsedValue::From(const CSSStyleValue& value) {
  return value.GetKind() == Kind::kUnparsed
             ? static_cast<const CSSUnparsedValue*>(&value)
             : nullptr;
}

CSSUnparsedValue::CSSUnparsedValue() : CSSStyleValue(Kind::kUnparsed) {}

CSSUnparsedValue::~CSSUnparsedValue() = default;

const bindings::WrapperTypeInfo* CSSUnparsedValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSUnparsedValue::kWrapperTypeInfo;
}

void CSSUnparsedValue::Trace(cppgc::Visitor* visitor) const {
  CSSStyleValue::Trace(visitor);
  visitor->Trace(segments_);
}

scoped_refptr<const CssValue> CSSUnparsedValue::ToCssValue() const {
  return base::MakeRefCounted<CssUnparsedDeclarationValue>(
      CssVariableData::Create(ToString(), /*is_animation_tainted=*/false,
                              /*is_attr_tainted=*/false,
                              /*has_references=*/false),
      /*context=*/nullptr);
}

bool CSSUnparsedValue::IsValidDeclarationValue() const {
  const std::u16string text = ToString();
  CssTokenStream stream(text);
  bool important = false;
  // Blink's StrictCSSParserContext(): the standard mode, with no URL.
  const auto context =
      base::MakeRefCounted<CssParserContext>(CssParserContext::Options(
          bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
              ->features()));
  return !!CssVariableParser::ConsumeUnparsedDeclaration(stream, {}, important,
                                                         *context);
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
  absl::flat_hash_set<const CSSUnparsedValue*> values_on_stack;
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
    absl::flat_hash_set<const CSSUnparsedValue*>& values_on_stack,
    std::u16string& text) const {
  if (!values_on_stack.insert(this).second) {
    return false;
  }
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
  values_on_stack.erase(this);
  return true;
}

}  // namespace mitto
