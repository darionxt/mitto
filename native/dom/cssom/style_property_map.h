// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The maps that write what they are given back to the declarations: those of a
// style rule, and those of an element's inline style.
//
// Upstream: third_party/blink/renderer/core/css/cssom/style_property_map.h
// Upstream: third_party/blink/renderer/core/css/cssom/style_property_map.cc
// Upstream: third_party/blink/renderer/core/css/cssom/declared_style_property_map.h
// Upstream: third_party/blink/renderer/core/css/cssom/declared_style_property_map.cc
// Upstream: third_party/blink/renderer/core/css/cssom/inline_style_property_map.h
// Upstream: third_party/blink/renderer/core/css/cssom/inline_style_property_map.cc

#ifndef MITTO_DOM_CSSOM_STYLE_PROPERTY_MAP_H_
#define MITTO_DOM_CSSOM_STYLE_PROPERTY_MAP_H_

#include <stdint.h>

#include <string>
#include <variant>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/cssom/style_property_map_read_only.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSStyleRule;
class CSSStyleValue;
class Element;

// https://drafts.css-houdini.org/css-typed-om-1/#stylepropertymap
class StylePropertyMap : public StylePropertyMapReadOnly {
 public:
  using Value = std::variant<CSSStyleValue*, std::u16string>;

  ~StylePropertyMap() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  uint32_t Size() const final;
  void Set(const std::u16string& property,
           const std::vector<Value>& values,
           bindings::ExceptionState& exception_state);
  void Append(const std::u16string& property,
              const std::vector<Value>& values,
              bindings::ExceptionState& exception_state);
  void Remove(const std::u16string& property,
              bindings::ExceptionState& exception_state);
  virtual void Clear() = 0;

 protected:
  using SetResult = MutableCssPropertyValueSet::SetResult;

  StylePropertyMap();

  // StylePropertyMapReadOnly:
  scoped_refptr<const CssValue> ValueOf(
      const CssPropertyName& name) const final;
  std::u16string ShorthandText(CssPropertyId shorthand) const final;
  std::vector<Entry> Entries() const override;

  // The declarations, or null for none.
  virtual const CssPropertyValueSet* Declarations() const = 0;
  // Lets `change` change the declarations, and tells whoever has to know.
  virtual void Change(
      base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change) = 0;
  // What the text of a shorthand is parsed in.
  virtual scoped_refptr<const CssParserContext> ParserContext() const = 0;

 private:
  void SetShorthand(CssPropertyId shorthand,
                    const std::vector<Value>& values,
                    const CssParserContext& context,
                    bindings::ExceptionState& exception_state);
  void SetLonghand(const CssPropertyName& name,
                   scoped_refptr<const CssValue> value);
};

// `styleMap` of a style rule.
class DeclaredStylePropertyMap final : public StylePropertyMap {
 public:
  explicit DeclaredStylePropertyMap(CSSStyleRule& owner_rule);
  ~DeclaredStylePropertyMap() override;

  void Trace(cppgc::Visitor* visitor) const override;

  void Clear() override;

 private:
  // StylePropertyMap:
  const CssPropertyValueSet* Declarations() const override;
  void Change(base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change)
      override;
  scoped_refptr<const CssParserContext> ParserContext() const override;

  // The map of a rule that is gone has no declarations.
  const cppgc::WeakMember<CSSStyleRule> owner_rule_;
};

// `attributeStyleMap` of an element.
class InlineStylePropertyMap final : public StylePropertyMap {
 public:
  explicit InlineStylePropertyMap(Element& owner_element);
  ~InlineStylePropertyMap() override;

  void Trace(cppgc::Visitor* visitor) const override;

  void Clear() override;

 private:
  // StylePropertyMap:
  // Gives an element without an inline style an empty one.
  std::vector<Entry> Entries() const override;
  const CssPropertyValueSet* Declarations() const override;
  void Change(base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change)
      override;
  scoped_refptr<const CssParserContext> ParserContext() const override;

  const cppgc::Member<Element> owner_element_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_STYLE_PROPERTY_MAP_H_
