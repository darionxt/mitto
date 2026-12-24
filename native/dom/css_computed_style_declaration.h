// Copyright (C) 2004 Zack Rusin <zack@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
// Copyright (C) 2011 Sencha, Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
// 02110-1301  USA
//
// What getComputedStyle() gives: the resolved values of an element or of one
// of its pseudo-elements, which a page can only read. Each read asks for the
// value as it is then.
//
// Upstream: third_party/blink/renderer/core/css/css_computed_style_declaration.h
// Upstream: third_party/blink/renderer/core/css/css_computed_style_declaration.cc

#ifndef MITTO_DOM_CSS_COMPUTED_STYLE_DECLARATION_H_
#define MITTO_DOM_CSS_COMPUTED_STYLE_DECLARATION_H_

#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/css_style_declaration.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class ComputedStyle;
class Element;
class LayoutObject;

// ComputableProperties(): the properties that a computed style lists, in their
// order, which are those that a page sees.
const std::vector<CssPropertyId>& ComputableProperties();

// The value of position-visibility in a Page whose Chrome Release spells it as
// those before 157 did, anchors-visible for anchor-visible, as Blink's
// CSSIdentifierValue does without PositionVisibilitySingularValues, for
// getComputedStyle() and computedStyleMap() alike. Null in one that spells it
// as Chrome 157 does.
scoped_refptr<const CssValue> PluralPositionVisibilityValue(
    const ComputedStyle& style);

// https://drafts.csswg.org/cssom/#resolved-values
class CSSComputedStyleDeclaration final : public CSSStyleDeclaration {
 public:
  // `pseudo_element` is the second argument of getComputedStyle(), or "".
  CSSComputedStyleDeclaration(Element& element,
                              std::u16string_view pseudo_element);
  ~CSSComputedStyleDeclaration() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // CSSStyleDeclaration. Each member that would change something throws.
  std::u16string CssText() const override;
  void SetCssText(const std::u16string& text,
                  bindings::ExceptionState& exception_state) override;
  uint32_t Length() const override;
  std::u16string Item(uint32_t index) const override;
  std::u16string GetPropertyValue(const std::u16string& name) const override;
  std::u16string GetPropertyPriority(const std::u16string& name) const override;
  void SetProperty(const std::u16string& name,
                   const std::u16string& value,
                   const std::u16string& priority,
                   bindings::ExceptionState& exception_state) override;
  std::u16string RemoveProperty(
      const std::u16string& name,
      bindings::ExceptionState& exception_state) override;

  // The resolved value of a property, or null where there is none, such as of
  // an invalid pseudo-element's or of a custom property that is not set. Every
  // value that a page reads comes from here.
  scoped_refptr<const CssValue> GetPropertyCssValue(
      const CssPropertyName& name) const;

 private:
  // CSSStyleDeclaration:
  std::u16string ValueOf(CssPropertyId property) const override;
  void SetValue(CssPropertyId unresolved_property,
                std::u16string_view custom_property_name,
                std::u16string_view value,
                bool important,
                bindings::ExceptionState& exception_state) override;

  // ComputeComputedStyle(): the style as it is now, or null where there is
  // none, such as out of the document.
  const ComputedStyle* Style() const;
  // Lays the document out if `name` is of a property that the element's box has
  // the value of, and gives that box, or null where there is none.
  const LayoutObject* UpdateLayoutFor(const CssPropertyName& name) const;
  // The names of the custom properties that the element has, which follow the
  // properties in the list.
  const std::vector<std::u16string>& CustomPropertyNames() const;

  const cppgc::Member<Element> element_;
  const CssPseudoElementArgument pseudo_element_;

  // The names that the last style asked for them has, for a page that goes
  // through the list.
  mutable scoped_refptr<const ComputedStyle> named_style_;
  mutable std::vector<std::u16string> custom_property_names_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_COMPUTED_STYLE_DECLARATION_H_
