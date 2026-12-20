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
// Upstream: third_party/blink/renderer/core/css/abstract_property_set_css_style_declaration.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_css_style_declaration.cc
// Upstream: third_party/blink/renderer/core/css/inline_css_style_declaration.cc
// Upstream: third_party/blink/renderer/core/css/style_attribute_mutation_scope.cc

#include "mitto/dom/property_set_css_style_declaration.h"

#include <cmath>
#include <optional>

#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/mutation_record.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

const bindings::RuntimeFeatureSet& Features() {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
}

}  // namespace

PropertySetCSSStyleDeclaration::PropertySetCSSStyleDeclaration() = default;

std::u16string PropertySetCSSStyleDeclaration::CssText() const {
  return PropertySet().AsText(Features());
}

void PropertySetCSSStyleDeclaration::SetCssText(
    const std::u16string& text,
    bindings::ExceptionState& exception_state) {
  Change([&](MutableCssPropertyValueSet& declarations) {
    ParseCssDeclarationList(declarations, text, *ParserContext());
    // The same text counts as a change too.
    return SetResult::kChangedPropertySet;
  });
}

uint32_t PropertySetCSSStyleDeclaration::Length() const {
  return base::checked_cast<uint32_t>(PropertySet().size());
}

std::u16string PropertySetCSSStyleDeclaration::Item(uint32_t index) const {
  const base::span<const CssPropertyValue> properties =
      PropertySet().Properties();
  return index < properties.size() ? properties[index].name().ToString()
                                   : std::u16string();
}

std::u16string PropertySetCSSStyleDeclaration::GetPropertyValue(
    const std::u16string& name) const {
  const bindings::RuntimeFeatureSet& features = Features();
  const std::optional<CssPropertyName> property =
      CssPropertyName::From(name, features);
  return property ? PropertySet().GetPropertyValue(*property, features)
                  : std::u16string();
}

std::u16string PropertySetCSSStyleDeclaration::GetPropertyPriority(
    const std::u16string& name) const {
  const bindings::RuntimeFeatureSet& features = Features();
  const std::optional<CssPropertyName> property =
      CssPropertyName::From(name, features);
  return property && PropertySet().PropertyIsImportant(*property, features)
             ? u"important"
             : u"";
}

void PropertySetCSSStyleDeclaration::SetProperty(
    const std::u16string& name,
    const std::u16string& value,
    const std::u16string& priority,
    bindings::ExceptionState& exception_state) {
  const CssPropertyId unresolved_property =
      UnresolvedCssPropertyId(name, Features());
  if (unresolved_property == CssPropertyId::kInvalid ||
      !IsPropertyValid(unresolved_property)) {
    return;
  }
  const bool important =
      base::EqualsCaseInsensitiveASCII(priority, u"important");
  if (!important && !priority.empty()) {
    return;
  }
  SetValue(unresolved_property, name, value, important, exception_state);
}

std::u16string PropertySetCSSStyleDeclaration::RemoveProperty(
    const std::u16string& name,
    bindings::ExceptionState& exception_state) {
  const bindings::RuntimeFeatureSet& features = Features();
  const std::optional<CssPropertyName> property =
      CssPropertyName::From(name, features);
  std::u16string old_value;
  if (property) {
    Change([&](MutableCssPropertyValueSet& declarations) {
      return declarations.RemoveProperty(*property, features, &old_value)
                 ? SetResult::kChangedPropertySet
                 : SetResult::kUnchanged;
    });
  }
  return old_value;
}

std::u16string PropertySetCSSStyleDeclaration::ValueOf(
    CssPropertyId property) const {
  return PropertySet().GetPropertyValue(CssPropertyName(property), Features());
}

void PropertySetCSSStyleDeclaration::SetValue(
    CssPropertyId unresolved_property,
    std::u16string_view custom_property_name,
    std::u16string_view value,
    bool important,
    bindings::ExceptionState& exception_state) {
  const bool is_custom = unresolved_property == CssPropertyId::kVariable;
  Change([&](MutableCssPropertyValueSet& declarations) {
    // https://drafts.csswg.org/cssom/#dom-cssstyledeclaration-setproperty:
    // an empty value removes the property.
    if (value.empty()) {
      const CssPropertyName name =
          is_custom
              ? CssPropertyName(std::u16string(custom_property_name))
              : CssPropertyName(ResolveCssPropertyId(unresolved_property));
      return declarations.RemoveProperty(name, Features())
                 ? SetResult::kChangedPropertySet
                 : SetResult::kUnchanged;
    }
    const scoped_refptr<const CssParserContext> context = ParserContext();
    return is_custom ? ParseCssValueForCustomProperty(
                           declarations, custom_property_name, value, important,
                           *context, IsKeyframeStyle())
                     : ParseCssValue(declarations, unresolved_property, value,
                                     important, *context);
  });
}

bool PropertySetCSSStyleDeclaration::SetNumber(
    CssPropertyId unresolved_property,
    double value) {
  const CssPropertyId property = ResolveCssPropertyId(unresolved_property);
  if (!std::isfinite(value) ||
      !CssProperty::Get(property).Has(CssProperty::kAcceptsNumericLiteral)) {
    return false;
  }
  Change([&](MutableCssPropertyValueSet& declarations) {
    return declarations.SetLonghandProperty(CssPropertyValue(
        CssPropertyName(property),
        CssNumericLiteralValue::Create(value, CssUnit::kNumber),
        /*important=*/false));
  });
  return true;
}

bool PropertySetCSSStyleDeclaration::IsKeyframeStyle() const {
  return false;
}

bool PropertySetCSSStyleDeclaration::IsPropertyValid(
    CssPropertyId unresolved_property) const {
  return true;
}

StyleRuleCSSStyleDeclaration::StyleRuleCSSStyleDeclaration(CSSRule& parent_rule)
    : parent_rule_(&parent_rule) {}

StyleRuleCSSStyleDeclaration::~StyleRuleCSSStyleDeclaration() = default;

void StyleRuleCSSStyleDeclaration::Trace(cppgc::Visitor* visitor) const {
  PropertySetCSSStyleDeclaration::Trace(visitor);
  visitor->Trace(parent_rule_);
}

CSSRule* StyleRuleCSSStyleDeclaration::ParentRule() const {
  return parent_rule_.Get();
}

const CssPropertyValueSet& StyleRuleCSSStyleDeclaration::PropertySet() const {
  return DeclarationsOf(parent_rule_->Rule());
}

void StyleRuleCSSStyleDeclaration::Change(
    base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change) {
  const CSSStyleSheet::RuleMutationScope scope(
      parent_rule_->ParentStyleSheet());
  const scoped_refptr<MutableCssPropertyValueSet> declarations =
      PropertySet().MutableCopy();
  // Whatever comes of it, as Blink's DidMutate() tells the sheet of each write,
  // and `all` can take other declarations away where its own stays the same.
  change(*declarations);
  parent_rule_->ReplaceRule(
      WithDeclarations(parent_rule_->Rule(), declarations));
}

scoped_refptr<const CssParserContext>
StyleRuleCSSStyleDeclaration::ParserContext() const {
  return parent_rule_->ParserContext();
}

bool StyleRuleCSSStyleDeclaration::IsKeyframeStyle() const {
  return StyleRuleKeyframe::Is(parent_rule_->Rule());
}

InlineCSSStyleDeclaration::InlineCSSStyleDeclaration(Element& element)
    : element_(&element) {}

InlineCSSStyleDeclaration::~InlineCSSStyleDeclaration() = default;

void InlineCSSStyleDeclaration::Trace(cppgc::Visitor* visitor) const {
  PropertySetCSSStyleDeclaration::Trace(visitor);
  visitor->Trace(element_);
}

const CssPropertyValueSet& InlineCSSStyleDeclaration::PropertySet() const {
  return element_->InlineStyleForScript();
}

void InlineCSSStyleDeclaration::Change(
    base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change) {
  // StyleAttributeMutationScope. The old value is read, which writes the style
  // attribute where it was not, only for someone who wants it.
  const QualifiedName name{.local_name = u"style"};
  MutationObserverInterestGroup* const observers =
      MutationObserverInterestGroup::CreateForAttributesMutation(*element_,
                                                                 name);
  const CustomElementDefinition* const definition =
      element_->GetCustomElementDefinition();
  const bool has_callback =
      definition && definition->HasAttributeChangedCallback(name);
  const auto attribute_value = [&] {
    const std::u16string* const value = element_->FindAttribute(name);
    return value ? std::optional(*value) : std::nullopt;
  };
  std::optional<std::u16string> old_value;
  if (has_callback || (observers && observers->IsOldValueRequested())) {
    old_value = attribute_value();
  }
  if (change(element_->InlineStyleToChange()) > SetResult::kUnchanged) {
    element_->DidChangeInlineStyle();
    if (observers) {
      observers->EnqueueMutationRecord(
          MutationRecord::CreateAttributes(element_.Get(), name, old_value));
    }
  }
  if (has_callback) {
    custom_element::EnqueueAttributeChangedCallback(*element_, name, old_value,
                                                    attribute_value());
  }
}

scoped_refptr<const CssParserContext> InlineCSSStyleDeclaration::ParserContext()
    const {
  return element_->GetDocument().ElementSheetParserContext();
}

}  // namespace mitto
