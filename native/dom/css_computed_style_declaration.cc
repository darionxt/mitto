// Copyright (C) 2004 Zack Rusin <zack@kde.org>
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
// Upstream: third_party/blink/renderer/core/css/css_computed_style_declaration.cc

#include "mitto/dom/css_computed_style_declaration.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/style_resolver.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/used_lengths.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/computed_value_layout.h"
#include "mitto/style/css_pseudo_id.h"
#include "mitto/style/custom_property.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

const bindings::RuntimeFeatureSet& Features() {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
}

// Whether Chrome reads the value of `property`, or of one of its longhands, off
// the box. Blink marks some shorthands themselves, but not those of the logical
// paddings.
bool IsLayoutDependent(CssPropertyId property) {
  const auto is_marked = [](CssPropertyId id) {
    return CssProperty::Get(id).Has(CssProperty::kLayoutDependent);
  };
  return is_marked(property) ||
         std::ranges::any_of(
             ShorthandForProperty(property, Features()).longhands, is_marked);
}

void ThrowReadOnly(std::string_view property_name,
                   bindings::ExceptionState& exception_state) {
  exception_state.ThrowDOMException(
      "NoModificationAllowedError",
      base::StrCat({"These styles are computed, and therefore the '",
                    property_name, "' property is read-only."}));
}

}  // namespace

scoped_refptr<const CssValue> PluralPositionVisibilityValue(
    const ComputedStyle& style) {
  if (Features().IsEnabled(
          bindings::RuntimeFeature::kPositionVisibilitySingularValues)) {
    return nullptr;
  }
  scoped_refptr<const CssValue> value =
      computed_value_conversion::ValueOf(style.GetPositionVisibility(), style);
  const auto* const list = DynamicTo<CssValueList>(value.get());
  if (!list) {
    return value;
  }
  CssValueList::Values keywords;
  for (const scoped_refptr<const CssValue>& item : *list) {
    const bool is_visible =
        To<CssIdentifierValue>(*item).value_id() == CssValueId::kAnchorVisible;
    keywords.push_back(is_visible ? base::MakeRefCounted<CssIdentifierValue>(
                                        CssValueId::kAnchorsVisible)
                                  : item);
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(keywords));
}

const std::vector<CssPropertyId>& ComputableProperties() {
  // The features stay as they are for as long as the process runs.
  static const base::NoDestructor<std::vector<CssPropertyId>> properties([] {
    const bindings::RuntimeFeatureSet& features = Features();
    std::vector<CssPropertyId> exposed;
    for (const CssPropertyId property : ComputableCssProperties()) {
      if (CssProperty::Get(property).IsWebExposed(features)) {
        exposed.push_back(property);
      }
    }
    return exposed;
  }());
  return *properties;
}

CSSComputedStyleDeclaration::CSSComputedStyleDeclaration(
    Element& element,
    std::u16string_view pseudo_element)
    : element_(&element),
      pseudo_element_(ParseCssPseudoElement(pseudo_element, Features())) {}

CSSComputedStyleDeclaration::~CSSComputedStyleDeclaration() = default;

void CSSComputedStyleDeclaration::Trace(cppgc::Visitor* visitor) const {
  CSSStyleDeclaration::Trace(visitor);
  visitor->Trace(element_);
}

std::u16string CSSComputedStyleDeclaration::CssText() const {
  return std::u16string();
}

void CSSComputedStyleDeclaration::SetCssText(
    const std::u16string& text,
    bindings::ExceptionState& exception_state) {
  exception_state.ThrowDOMException(
      "NoModificationAllowedError",
      "These styles are computed, and therefore read-only.");
}

uint32_t CSSComputedStyleDeclaration::Length() const {
  // Node::InActiveDocument().
  const Window* const window = element_->GetDocument().DefaultView();
  if (!element_->IsConnected() || !window || !window->HasContext() ||
      !pseudo_element_.is_valid) {
    return 0;
  }
  return base::checked_cast<uint32_t>(ComputableProperties().size() +
                                      CustomPropertyNames().size());
}

std::u16string CSSComputedStyleDeclaration::Item(uint32_t index) const {
  if (index >= Length()) {
    return std::u16string();
  }
  const std::vector<CssPropertyId>& properties = ComputableProperties();
  return index < properties.size()
             ? CssPropertyName(properties[index]).ToString()
             : CustomPropertyNames()[index - properties.size()];
}

std::u16string CSSComputedStyleDeclaration::GetPropertyValue(
    const std::u16string& name) const {
  const std::optional<CssPropertyName> property =
      CssPropertyName::From(name, Features());
  if (!property) {
    return std::u16string();
  }
  const scoped_refptr<const CssValue> value = GetPropertyCssValue(*property);
  return value ? value->CssText() : std::u16string();
}

std::u16string CSSComputedStyleDeclaration::GetPropertyPriority(
    const std::u16string& name) const {
  return std::u16string();
}

void CSSComputedStyleDeclaration::SetProperty(
    const std::u16string& name,
    const std::u16string& value,
    const std::u16string& priority,
    bindings::ExceptionState& exception_state) {
  ThrowReadOnly(base::UTF16ToUTF8(name), exception_state);
}

std::u16string CSSComputedStyleDeclaration::RemoveProperty(
    const std::u16string& name,
    bindings::ExceptionState& exception_state) {
  ThrowReadOnly(base::UTF16ToUTF8(name), exception_state);
  return std::u16string();
}

scoped_refptr<const CssValue> CSSComputedStyleDeclaration::GetPropertyCssValue(
    const CssPropertyName& name) const {
  const auto report_known_gap = [] {
    bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
        ->ReportKnownGapOfBehaviour("Window.prototype.getComputedStyle");
  };
  const PseudoId pseudo_id = PseudoIdOfSelector(pseudo_element_.type);
  const LayoutObject* const layout_object = UpdateLayoutFor(name);
  const ComputedStyle* const style = Style();
  if (!style) {
    return nullptr;
  }
  if (name.IsCustomProperty()) {
    return CustomPropertyValue(*style, name.custom_property_name());
  }

  const bool is_element = pseudo_id == kPseudoIdNone;
  // A pseudo-element with display: contents has a layout object all the same.
  const bool has_box =
      !style->IsEnsuredInDisplayNone() && style->Display() != EDisplay::kNone &&
      (is_element
           ? style->Display() != EDisplay::kContents
           : TakesBoxOfPseudoElement(
                 *element_, *element_->GetComputedStyleOrEnsured(), pseudo_id));
  // An undisplayed <g> of an icon has a layout object too, for the resources in
  // it.
  if (name.id() == CssPropertyId::kTransform && !has_box &&
      !(is_element && layout_object)) {
    return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNone);
  }
  if (name.id() == CssPropertyId::kPositionVisibility) {
    if (scoped_refptr<const CssValue> plural =
            PluralPositionVisibilityValue(*style)) {
      return plural;
    }
  }
  scoped_refptr<const CssValue> value;
  bool is_known_gap = false;
  if (name.id() == CssPropertyId::kOverlay && is_element && has_box &&
      pseudo_class_state::IsInTopLayer(*element_)) {
    value = computed_value_conversion::ValueOf(style->Overlay(), *style);
  } else if (layout_object) {
    const BoxUsedLengths used_lengths(*layout_object);
    value = used_lengths.TransformValueOf(name.id(), *style);
    if (!value) {
      value = ComputedValue(name.id(), *style, CssValuePhase::kResolvedValue,
                            &used_lengths);
    }
    is_known_gap = used_lengths.IsKnownGap(name.id());
  } else {
    value = ComputedValue(name.id(), *style, CssValuePhase::kResolvedValue);
    // Blink has no box either in a frame that has never had one, nor for an
    // element of the top layer that hidden content has.
    is_known_gap = has_box && IsLayoutDependent(name.id()) &&
                   !WasHiddenByAncestor(*element_, pseudo_id) &&
                   !element_->GetDocument().IsInFrameWithoutBox();
  }
  // Or a value that no style has yet.
  if (is_known_gap || (!value && !HoldsValueOf(name.id()))) {
    report_known_gap();
  }
  return value;
}

const LayoutObject* CSSComputedStyleDeclaration::UpdateLayoutFor(
    const CssPropertyName& name) const {
  // UpdateStyleAndLayoutIfNeeded(). These two give their longhands' used values
  // without asking for a layout, so they go by the last one.
  const bool goes_by_last_layout = name.id() == CssPropertyId::kPaddingBlock ||
                                   name.id() == CssPropertyId::kPaddingInline;
  if (name.IsCustomProperty() || !element_->IsConnected() ||
      !pseudo_element_.is_valid ||
      !(goes_by_last_layout ||
        CssProperty::Get(name.id()).Has(CssProperty::kLayoutDependent))) {
    return nullptr;
  }
  Document& document = element_->GetDocument();
  document.UpdateStyleAndLayoutTree();
  const PseudoId pseudo_id = PseudoIdOfSelector(pseudo_element_.type);
  const bool is_pseudo_element = pseudo_id != kPseudoIdNone;
  if (!goes_by_last_layout && (WasHiddenByAncestor(*element_, pseudo_id) ||
                               document.IsInHiddenFrame())) {
    // Only a read of its geometry gives it a box.
    document.UpdateStyleAndLayoutForNode(*element_, is_pseudo_element);
  }
  const Element* const styled_element =
      pseudo_id == kPseudoIdNone ? element_.Get()
                                 : element_->GetStyledPseudoElement(pseudo_id);
  if (!styled_element || !styled_element->GetLayoutObject()) {
    return nullptr;
  }
  // CSSProperty::IsLayoutDependent(): neither does a property of an inline box,
  // so that one that sticks gives the insets that its last layout found.
  const LayoutObject* const layout_object = styled_element->GetLayoutObject();
  if (goes_by_last_layout ||
      !(layout_object->IsBox() || layout_object->IsSVG())) {
    return layout_object;
  }
  document.UpdateStyleAndLayoutForNode(*element_, is_pseudo_element);
  return styled_element->GetLayoutObject();
}

const ComputedStyle* CSSComputedStyleDeclaration::Style() const {
  return pseudo_element_.is_valid
             ? element_->EnsureComputedStyle(
                   PseudoIdOfSelector(pseudo_element_.type),
                   pseudo_element_.argument)
             : nullptr;
}

std::u16string CSSComputedStyleDeclaration::ValueOf(
    CssPropertyId property) const {
  const scoped_refptr<const CssValue> value =
      GetPropertyCssValue(CssPropertyName(property));
  return value ? value->CssText() : std::u16string();
}

void CSSComputedStyleDeclaration::SetValue(
    CssPropertyId unresolved_property,
    std::u16string_view custom_property_name,
    std::u16string_view value,
    bool important,
    bindings::ExceptionState& exception_state) {
  ThrowReadOnly(CssProperty::Get(unresolved_property).name, exception_state);
}

const std::vector<std::u16string>&
CSSComputedStyleDeclaration::CustomPropertyNames() const {
  const ComputedStyle* const style = Style();
  if (style != named_style_.get()) {
    named_style_ = style;
    custom_property_names_ =
        style ? style->GetVariableNames() : std::vector<std::u16string>();
  }
  return custom_property_names_;
}

}  // namespace mitto
