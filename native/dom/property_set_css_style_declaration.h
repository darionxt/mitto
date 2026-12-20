// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2011 Research In Motion Limited. All rights reserved.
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
// The `style` of a rule and of an element: a CSSStyleDeclaration of a
// CssPropertyValueSet.
//
// A rule does not change, so a write to its `style` gives it another one, with
// a changed copy of its declarations (CSSRule::ReplaceRule()). An element has
// its set to itself while script writes it, and its style attribute takes the
// text only once something reads the attribute (Element::InlineStyle()).
//
// Upstream: third_party/blink/renderer/core/css/abstract_property_set_css_style_declaration.h
// Upstream: third_party/blink/renderer/core/css/abstract_property_set_css_style_declaration.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_css_style_declaration.h
// Upstream: third_party/blink/renderer/core/css/style_rule_css_style_declaration.cc
// Upstream: third_party/blink/renderer/core/css/inline_css_style_declaration.h
// Upstream: third_party/blink/renderer/core/css/inline_css_style_declaration.cc
// Upstream: third_party/blink/renderer/core/css/style_attribute_mutation_scope.cc

#ifndef MITTO_DOM_PROPERTY_SET_CSS_STYLE_DECLARATION_H_
#define MITTO_DOM_PROPERTY_SET_CSS_STYLE_DECLARATION_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/functional/function_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/css_style_declaration.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSRule;
class Element;

class PropertySetCSSStyleDeclaration : public CSSStyleDeclaration {
 public:
  // CSSStyleDeclaration:
  std::u16string CssText() const final;
  void SetCssText(const std::u16string& text,
                  bindings::ExceptionState& exception_state) final;
  uint32_t Length() const final;
  std::u16string Item(uint32_t index) const final;
  std::u16string GetPropertyValue(const std::u16string& name) const final;
  std::u16string GetPropertyPriority(const std::u16string& name) const final;
  void SetProperty(const std::u16string& name,
                   const std::u16string& value,
                   const std::u16string& priority,
                   bindings::ExceptionState& exception_state) final;
  std::u16string RemoveProperty(
      const std::u16string& name,
      bindings::ExceptionState& exception_state) final;

 protected:
  using SetResult = MutableCssPropertyValueSet::SetResult;

  PropertySetCSSStyleDeclaration();

  // CSSStyleDeclaration:
  std::u16string ValueOf(CssPropertyId property) const final;
  void SetValue(CssPropertyId unresolved_property,
                std::u16string_view custom_property_name,
                std::u16string_view value,
                bool important,
                bindings::ExceptionState& exception_state) final;
  bool SetNumber(CssPropertyId unresolved_property, double value) final;

  virtual const CssPropertyValueSet& PropertySet() const = 0;
  // Lets `change` change the declarations, and tells whoever has to know, as
  // Blink's WillMutate() and DidMutate() do around a change.
  virtual void Change(
      base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change) = 0;
  // What a value is parsed in, but for the mode, which is the declarations'.
  virtual scoped_refptr<const CssParserContext> ParserContext() const = 0;
  // Whether they are a keyframe's, whose custom properties are tainted:
  // https://drafts.csswg.org/css-variables/#animation-tainted
  virtual bool IsKeyframeStyle() const;
  // Whether setProperty() sets the property or alias, or kVariable.
  virtual bool IsPropertyValid(CssPropertyId unresolved_property) const;
};

// The `style` of a rule, whose declarations are DeclarationsOf() it.
class StyleRuleCSSStyleDeclaration : public PropertySetCSSStyleDeclaration {
 public:
  explicit StyleRuleCSSStyleDeclaration(CSSRule& parent_rule);
  ~StyleRuleCSSStyleDeclaration() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // CSSStyleDeclaration:
  CSSRule* ParentRule() const final;

 private:
  // PropertySetCSSStyleDeclaration:
  const CssPropertyValueSet& PropertySet() const final;
  void Change(base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change)
      final;
  scoped_refptr<const CssParserContext> ParserContext() const final;
  bool IsKeyframeStyle() const final;

  const cppgc::Member<CSSRule> parent_rule_;
};

// The `style` of an element, whose declarations are its InlineStyle().
class InlineCSSStyleDeclaration final : public PropertySetCSSStyleDeclaration {
 public:
  explicit InlineCSSStyleDeclaration(Element& element);
  ~InlineCSSStyleDeclaration() override;

  void Trace(cppgc::Visitor* visitor) const override;

 private:
  // PropertySetCSSStyleDeclaration:
  const CssPropertyValueSet& PropertySet() const override;
  // Mutation observers get a record of a change, and a custom element its
  // attributeChangedCallback for each write, whether or not it changed
  // anything.
  void Change(base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change)
      override;
  scoped_refptr<const CssParserContext> ParserContext() const override;

  const cppgc::Member<Element> element_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PROPERTY_SET_CSS_STYLE_DECLARATION_H_
