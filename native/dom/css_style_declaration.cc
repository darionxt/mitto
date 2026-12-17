// Copyright (C) 2007-2011 Google Inc. All rights reserved.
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
//
// Upstream: third_party/blink/renderer/core/css/css_style_declaration.cc

#include "mitto/dom/css_style_declaration.h"

#include <algorithm>
#include <utility>

#include "base/functional/function_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_style_declaration.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/property_set_css_style_declaration.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

const bindings::RuntimeFeatureSet& Features() {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
}

// CssPropertyInfo(): the property or alias that the member `name` is for,
// such as backgroundPositionY, webkitTransform or background-position-y, or
// kInvalid.
CssPropertyId PropertyOfMember(std::u16string_view name) {
  if (name.empty()) {
    return CssPropertyId::kInvalid;
  }
  std::u16string property_name;
  property_name.reserve(name.size() + 4);
  // Both webkitTransform and WebkitTransform are members.
  if (name.starts_with(u"webkit") || name.starts_with(u"Webkit")) {
    property_name.push_back(u'-');
  } else if (base::IsAsciiUpper(name.front())) {
    return CssPropertyId::kInvalid;
  }
  bool has_dash = false;
  bool has_upper = base::IsAsciiUpper(name.front());
  property_name.push_back(base::ToLowerASCII(name.front()));
  for (const char16_t c : name.substr(1)) {
    if (base::IsAsciiUpper(c)) {
      has_upper = true;
      property_name.push_back(u'-');
      property_name.push_back(base::ToLowerASCII(c));
    } else {
      has_dash = has_dash || c == u'-';
      property_name.push_back(c);
    }
  }
  // Such as "border-rightColor".
  if (has_dash && has_upper) {
    return CssPropertyId::kInvalid;
  }
  const CssPropertyId property =
      UnresolvedCssPropertyId(property_name, Features());
  // A custom property is no member.
  return property == CssPropertyId::kVariable ? CssPropertyId::kInvalid
                                              : property;
}

// The declarations of a Known Gap.
class DeclarationsOfNoRule : public PropertySetCSSStyleDeclaration {
 public:
  DeclarationsOfNoRule() = default;
  ~DeclarationsOfNoRule() override = default;

 private:
  // PropertySetCSSStyleDeclaration:
  const CssPropertyValueSet& PropertySet() const override {
    return *declarations_;
  }
  void Change(base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change)
      override {
    change(*declarations_);
  }
  scoped_refptr<const CssParserContext> ParserContext() const override {
    CssParserContext::Options options;
    options.features = Features();
    return base::MakeRefCounted<CssParserContext>(std::move(options));
  }

  const scoped_refptr<MutableCssPropertyValueSet> declarations_ =
      base::MakeRefCounted<MutableCssPropertyValueSet>(
          CssParserMode::kHtmlStandardMode);
};

}  // namespace

// static
bindings::ScriptWrappable* CSSStyleDeclaration::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DeclarationsOfNoRule>(
      info, bindings::V8CSSStyleDeclaration::kWrapperTypeInfo);
}

CSSStyleDeclaration::CSSStyleDeclaration() = default;

CSSStyleDeclaration::~CSSStyleDeclaration() = default;

const bindings::WrapperTypeInfo* CSSStyleDeclaration::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSStyleDeclaration::kWrapperTypeInfo;
}

CSSRule* CSSStyleDeclaration::ParentRule() const {
  return nullptr;
}

std::u16string CSSStyleDeclaration::CssFloat() const {
  return ValueOf(CssPropertyId::kFloat);
}

void CSSStyleDeclaration::SetCssFloat(
    const std::u16string& value,
    bindings::ExceptionState& exception_state) {
  SetValue(CssPropertyId::kFloat, std::u16string_view(), value,
           /*important=*/false, exception_state);
}

std::optional<std::u16string> CSSStyleDeclaration::AnonymousNamedGetter(
    const std::u16string& name) const {
  const CssPropertyId unresolved_property = PropertyOfMember(name);
  if (unresolved_property == CssPropertyId::kInvalid) {
    return std::nullopt;
  }
  return ValueOf(ResolveCssPropertyId(unresolved_property));
}

bool CSSStyleDeclaration::AnonymousNamedSetter(const std::u16string& name,
                                               v8::Local<v8::Value> value) {
  const CssPropertyId unresolved_property = PropertyOfMember(name);
  if (unresolved_property == CssPropertyId::kInvalid) {
    return false;
  }
  if (value->IsNumber() &&
      SetNumber(unresolved_property, value.As<v8::Number>()->Value())) {
    return true;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  bindings::ExceptionState exception_state(isolate);
  std::u16string text;
  if (bindings::FromV8StringNullToEmpty(isolate, value, &text)) {
    SetValue(unresolved_property, std::u16string_view(), text,
             /*important=*/false, exception_state);
  }
  return true;
}

std::vector<std::u16string> CSSStyleDeclaration::NamedPropertyEnumerator()
    const {
  const bindings::RuntimeFeatureSet& features = Features();
  std::vector<std::u16string> names;
  names.reserve(CssPropertyTable().size());
  // Without kInvalid and kVariable, which are no property's.
  for (const CssProperty& property :
       CssPropertyTable().subspan(static_cast<size_t>(kFirstCssPropertyId))) {
    if (property.IsWebExposed(features)) {
      names.push_back(base::ASCIIToUTF16(property.js_name));
    }
  }
  std::ranges::sort(names);
  return names;
}

bool CSSStyleDeclaration::NamedPropertyQuery(const std::u16string& name) const {
  return PropertyOfMember(name) != CssPropertyId::kInvalid;
}

bool CSSStyleDeclaration::SetNumber(CssPropertyId unresolved_property,
                                    double value) {
  return false;
}

}  // namespace mitto
