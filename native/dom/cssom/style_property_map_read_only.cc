// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/style_property_map_read_only.h"

#include <stddef.h>

#include <optional>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_style_property_map_read_only.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "mitto/dom/cssom/css_unsupported_style_value.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace mitto {

class StylePropertyMapReadOnly::IterationSource final
    : public bindings::PairIterationSource {
 public:
  explicit IterationSource(std::vector<Entry> entries)
      : entries_(std::move(entries)) {}

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    if (next_ >= entries_.size()) {
      return false;
    }
    const auto& [name, css_value] = entries_[next_++];
    if (kind != bindings::PairIterationKind::kValue) {
      *key = bindings::ToV8String(isolate, name.ToString());
    }
    if (kind != bindings::PairIterationKind::kKey) {
      CSSStyleValueVector values;
      AppendStyleValuesFromCssValue(name, *css_value, values);
      *value = bindings::ToV8Array(isolate, ValuesForScript(values));
    }
    return true;
  }

 private:
  const std::vector<Entry> entries_;
  size_t next_ = 0;
};

namespace {

// A map of no declarations, which a Known Gap gives.
class StylePropertyMapForKnownGap : public StylePropertyMapReadOnly {
 public:
  uint32_t Size() const override { return 0; }

 protected:
  scoped_refptr<const CssValue> ValueOf(
      const CssPropertyName& name) const override {
    return nullptr;
  }
  std::u16string ShorthandText(CssPropertyId shorthand) const override {
    return u"";
  }
  std::vector<Entry> Entries() const override { return {}; }
};

}  // namespace

StylePropertyMapReadOnly::StylePropertyMapReadOnly() = default;

StylePropertyMapReadOnly::~StylePropertyMapReadOnly() = default;

// static
bindings::ScriptWrappable* StylePropertyMapReadOnly::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<StylePropertyMapForKnownGap>(
      info, bindings::V8StylePropertyMapReadOnly::kWrapperTypeInfo);
}

const bindings::WrapperTypeInfo* StylePropertyMapReadOnly::GetWrapperTypeInfo()
    const {
  return &bindings::V8StylePropertyMapReadOnly::kWrapperTypeInfo;
}

v8::Local<v8::Value> StylePropertyMapReadOnly::Get(
    const std::u16string& property,
    bindings::ExceptionState& exception_state) const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  CSSStyleValueVector values;
  AppendValues(property, values, exception_state);
  return values.empty() ? v8::Undefined(isolate).As<v8::Value>()
                        : bindings::ToV8(isolate, values[0]);
}

std::vector<CSSStyleValue*> StylePropertyMapReadOnly::GetAll(
    const std::u16string& property,
    bindings::ExceptionState& exception_state) const {
  CSSStyleValueVector values;
  AppendValues(property, values, exception_state);
  return ValuesForScript(values);
}

bool StylePropertyMapReadOnly::Has(
    const std::u16string& property,
    bindings::ExceptionState& exception_state) const {
  CSSStyleValueVector values;
  AppendValues(property, values, exception_state);
  return !values.empty();
}

bindings::PairIterationSource* StylePropertyMapReadOnly::CreateIterationSource()
    const {
  return bindings::MakeGarbageCollected<IterationSource>(Entries());
}

void StylePropertyMapReadOnly::AppendValues(
    const std::u16string& property,
    CSSStyleValueVector& result,
    bindings::ExceptionState& exception_state) const {
  const std::optional<CssPropertyName> name = CssPropertyName::From(
      property,
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  if (!name) {
    exception_state.ThrowTypeError(
        base::StrCat({"Invalid propertyName: ", base::UTF16ToUTF8(property)}));
    return;
  }
  if (!name->IsCustomProperty() && CssProperty::Get(name->id()).IsShorthand()) {
    std::u16string text = ShorthandText(name->id());
    if (!text.empty()) {
      result.push_back(bindings::MakeGarbageCollected<CSSUnsupportedStyleValue>(
          *name, std::move(text)));
    }
    return;
  }
  if (const scoped_refptr<const CssValue> value = ValueOf(*name)) {
    AppendStyleValuesFromCssValue(*name, *value, result);
  }
}

}  // namespace mitto
