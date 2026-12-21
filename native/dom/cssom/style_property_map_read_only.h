// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Declarations as the Typed OM's values by their properties' names.
//
// Upstream: third_party/blink/renderer/core/css/cssom/style_property_map_read_only.h
// Upstream: third_party/blink/renderer/core/css/cssom/style_property_map_read_only_main_thread.h
// Upstream: third_party/blink/renderer/core/css/cssom/style_property_map_read_only_main_thread.cc

#ifndef MITTO_DOM_CSSOM_STYLE_PROPERTY_MAP_READ_ONLY_H_
#define MITTO_DOM_CSSOM_STYLE_PROPERTY_MAP_READ_ONLY_H_

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/style_value_factory.h"
#include "v8/include/v8-local-handle.h"

namespace v8 {
class Value;
}  // namespace v8

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSStyleValue;

// https://drafts.css-houdini.org/css-typed-om-1/#the-stylepropertymap
class StylePropertyMapReadOnly : public bindings::ScriptWrappable {
 public:
  ~StylePropertyMapReadOnly() override;

  // An empty one whose wrapper is of `info`, for a Known Gap that gives one,
  // such as computedStyleMap().
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  v8::Local<v8::Value> Get(const std::u16string& property,
                           bindings::ExceptionState& exception_state) const;
  std::vector<CSSStyleValue*> GetAll(
      const std::u16string& property,
      bindings::ExceptionState& exception_state) const;
  bool Has(const std::u16string& property,
           bindings::ExceptionState& exception_state) const;
  virtual uint32_t Size() const = 0;
  // Over the entries as they are when the iterator is made.
  bindings::PairIterationSource* CreateIterationSource() const;

 protected:
  using Entry = std::pair<CssPropertyName, scoped_refptr<const CssValue>>;

  StylePropertyMapReadOnly();

  // The value of a longhand or custom property, or null.
  virtual scoped_refptr<const CssValue> ValueOf(
      const CssPropertyName& name) const = 0;
  // The value that the longhands of `shorthand` make up, or "".
  virtual std::u16string ShorthandText(CssPropertyId shorthand) const = 0;
  virtual std::vector<Entry> Entries() const = 0;

 private:
  class IterationSource;

  // Appends the values of `property`, if it has any.
  void AppendValues(const std::u16string& property,
                    CSSStyleValueVector& result,
                    bindings::ExceptionState& exception_state) const;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_STYLE_PROPERTY_MAP_READ_ONLY_H_
