// Copyright (C) 2004, 2005, 2006, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2009, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2004, 2005, 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
// Copyright (C) 2004, 2005, 2006 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) 2014 Google, Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2010 Rob Buis <rwlbuis@gmail.com>
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2010 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) 2009 Cameron McCormack <cam@mcc.id.au>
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
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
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

#include "mitto/dom/svg_element.h"

#include <algorithm>

#include "base/auto_reset.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_handler_attributes.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/svg_elements.h"

namespace mitto {

// static
SVGElement* SVGElement::Create(Document& document,
                               const std::u16string& local_name) {
  return bindings::MakeGarbageCollected<SVGElement>(document, local_name);
}

SVGElement::SVGElement(Document& document, const std::u16string& local_name)
    : Element(document, html_names::kSvgNamespace, std::nullopt, local_name) {}

SVGElement::~SVGElement() = default;

Node::InsertionNotificationRequest SVGElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      Element::InsertedInto(insertion_point);
  HideNonce();
  return request;
}

const bindings::WrapperTypeInfo* SVGElement::GetWrapperTypeInfo() const {
  return &bindings::V8SVGElement::kWrapperTypeInfo;
}

void SVGElement::AccessKeyAction() {
  EventDispatcher::DispatchSimulatedClickFromUserAgent(*this);
}

void SVGElement::Trace(cppgc::Visitor* visitor) const {
  Element::Trace(visitor);
  animated_values_.Trace(visitor);
}

bool IsSVGElement(const Node* node) {
  return node && node->IsElementNode() &&
         static_cast<const Element*>(node)->TagQName().namespace_uri ==
             html_names::kSvgNamespace;
}

namespace {

bool IsSVGElementNamed(const Node* node, std::u16string_view local_name) {
  return IsSVGElement(node) &&
         static_cast<const Element*>(node)->LocalName() == local_name;
}

// The elements that have a layout object in any parent of SVG, but for g,
// marker and svg.
constexpr std::u16string_view kRenderedElements[] = {
    u"a",       u"circle",  u"clipPath",       u"defs",
    u"ellipse", u"filter",  u"foreignObject",  u"image",
    u"line",    u"mask",    u"linearGradient", u"path",
    u"pattern", u"polygon", u"polyline",       u"radialGradient",
    u"rect",    u"switch",  u"symbol",         u"text",
    u"use"};

// The classes with SVGFilterPrimitiveStandardAttributes, which have one in a
// filter.
constexpr std::u16string_view kFilterPrimitives[] = {u"feBlend",
                                                     u"feColorMatrix",
                                                     u"feComponentTransfer",
                                                     u"feComposite",
                                                     u"feConvolveMatrix",
                                                     u"feDiffuseLighting",
                                                     u"feDisplacementMap",
                                                     u"feDropShadow",
                                                     u"feFlood",
                                                     u"feGaussianBlur",
                                                     u"feImage",
                                                     u"feMerge",
                                                     u"feMorphology",
                                                     u"feOffset",
                                                     u"feSpecularLighting",
                                                     u"feTile",
                                                     u"feTurbulence"};

}  // namespace

bool IsOutermostSVGSVGElement(const SVGElement& element) {
  if (element.LocalName() != u"svg") {
    return false;
  }
  const Node* const parent = element.ParentNode();
  return !parent || IsSVGElementNamed(parent, u"foreignObject") ||
         !IsSVGElement(parent);
}

namespace {

// HasLoadListener(): a listener of load at the element, or one that captures
// it at an ancestor.
bool HasLoadListener(const Element& element) {
  if (element.HasEventListeners(u"load")) {
    return true;
  }
  for (const Element* ancestor = element.ParentElement(); ancestor;
       ancestor = ancestor->ParentElement()) {
    if (ancestor->HasCapturingEventListeners(u"load")) {
      return true;
    }
  }
  return false;
}

}  // namespace

bool SVGElement::IsStructurallyExternal() const {
  return false;
}

bool SVGElement::HaveLoadedRequiredResources() {
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (IsSVGElement(child) &&
        !static_cast<SVGElement*>(child)->HaveLoadedRequiredResources()) {
      return false;
    }
  }
  return true;
}

bool SVGElement::SendSVGLoadEventIfPossible() {
  if (!HaveLoadedRequiredResources()) {
    return false;
  }
  if ((IsStructurallyExternal() || LocalName() == u"svg") &&
      HasLoadListener(*this)) {
    bindings::EventInit init;
    Event* const event = Event::Create(u"load", init);
    event->SetTrusted(true);
    DispatchEvent(event);
  }
  return true;
}

void SVGElement::SendSVGLoadEventToSelfAndAncestorChainIfPossible() {
  if (IsOutermostSVGSVGElement(*this)) {
    return;
  }
  // The parent from before the event, which may change the tree. A Page has
  // no use element's shadow tree to walk out of.
  Element* const parent = ParentElement();
  if (!SendSVGLoadEventIfPossible() || GetDocument().LoadEventFinished()) {
    return;
  }
  if (IsSVGElement(parent)) {
    static_cast<SVGElement*>(parent)
        ->SendSVGLoadEventToSelfAndAncestorChainIfPossible();
  }
}

bool SVGElement::LayoutObjectIsNeeded(EDisplay display) const {
  const bool is_displayed =
      display != EDisplay::kNone && display != EDisplay::kContents;
  const std::u16string_view name = LocalName();
  // <svg> elements don't need an SVG parent to render.
  if (name == u"svg") {
    return is_displayed;
  }
  const Node* const parent = ParentNode();
  if (!IsSVGElement(parent)) {
    return false;
  }
  // These two have one even if display is set to 'none'.
  if (name == u"g" || name == u"marker") {
    return true;
  }
  if (!is_displayed) {
    return false;
  }
  if (name == u"tspan") {
    return IsSVGElementNamed(parent, u"a") ||
           IsSVGElementNamed(parent, u"text") ||
           IsSVGElementNamed(parent, u"textPath") ||
           IsSVGElementNamed(parent, u"tspan");
  }
  if (name == u"textPath") {
    return IsSVGElementNamed(parent, u"a") ||
           IsSVGElementNamed(parent, u"text");
  }
  if (std::ranges::contains(kFilterPrimitives, name)) {
    return IsSVGElementNamed(parent, u"filter");
  }
  return std::ranges::contains(kRenderedElements, name);
}

SVGSVGElement* SVGElement::OwnerSVGElement() const {
  if (IsOutermostSVGSVGElement(*this)) {
    return nullptr;
  }
  for (Node* node = ParentNode(); node; node = node->ParentNode()) {
    if (IsSVGElementNamed(node, u"svg")) {
      return static_cast<SVGSVGElement*>(node);
    }
  }
  return nullptr;
}

SVGElement* SVGElement::ViewportElement() const {
  for (Node* node = ParentNode(); node; node = node->ParentNode()) {
    if (IsSVGElementNamed(node, u"svg") || IsSVGElementNamed(node, u"image") ||
        IsSVGElementNamed(node, u"symbol")) {
      return static_cast<SVGElement*>(node);
    }
  }
  return nullptr;
}

SVGAnimatedString* SVGElement::ClassName() {
  return AnimatedString(u"class");
}

SVGAnimatedString* SVGElement::Href() {
  return AnimatedString(u"href");
}

SVGAnimatedString* SVGElement::Result() {
  return AnimatedString(u"result");
}

SVGStringList* SVGElement::RequiredExtensions() {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(u"requiredExtensions", SVGPairHalf::kNone)) {
    return static_cast<SVGStringList*>(value);
  }
  SVGStringList* const value =
      SVGStringList::Create(*this, u"requiredExtensions", u' ');
  animated_values_.push_back(value);
  return value;
}

SVGStringList* SVGElement::SystemLanguage() {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(u"systemLanguage", SVGPairHalf::kNone)) {
    return static_cast<SVGStringList*>(value);
  }
  SVGStringList* const value =
      SVGStringList::Create(*this, u"systemLanguage", u',');
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedRect* SVGElement::ViewBox() {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(u"viewBox", SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedRect*>(value);
  }
  SVGAnimatedRect* const value = SVGAnimatedRect::Create(*this);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedPreserveAspectRatio* SVGElement::PreserveAspectRatio() {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(u"preserveAspectRatio", SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedPreserveAspectRatio*>(value);
  }
  SVGAnimatedPreserveAspectRatio* const value =
      SVGAnimatedPreserveAspectRatio::Create(*this);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedAngle* SVGElement::AnimatedOrient() {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(u"orient", SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedAngle*>(value);
  }
  SVGAnimatedAngle* const value = SVGAnimatedAngle::Create(*this);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedPointList* SVGElement::AnimatedPointList() {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(u"points", SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedPointList*>(value);
  }
  SVGAnimatedPointList* const value = SVGAnimatedPointList::Create(*this);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedTransformList* SVGElement::AnimatedTransformList(
    std::u16string_view attribute) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedTransformList*>(value);
  }
  SVGAnimatedTransformList* const value =
      SVGAnimatedTransformList::Create(*this, attribute);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedNumberList* SVGElement::AnimatedNumberList(
    std::u16string_view attribute) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedNumberList*>(value);
  }
  SVGAnimatedNumberList* const value =
      SVGAnimatedNumberList::Create(*this, attribute);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedLengthList* SVGElement::AnimatedLengthList(
    std::u16string_view attribute,
    SVGLengthMode mode) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedLengthList*>(value);
  }
  SVGAnimatedLengthList* const value =
      SVGAnimatedLengthList::Create(*this, attribute, mode);
  animated_values_.push_back(value);
  return value;
}

void SVGElement::SynchronizeAnimatedAttribute(
    const QualifiedName& name,
    const std::optional<std::u16string>& value) {
  {
    const base::AutoReset<bool> synchronizing(&synchronizing_, true);
    if (value) {
      SetSynchronizedLazyAttribute(name, *value);
    } else {
      RemoveSynchronizedLazyAttribute(name);
    }
  }
  // SVGElement::BaseValueChanged().
  SvgAttributeChanged(name);
}

void SVGElement::DidCloneAttributes() {
  for (const Attribute& attribute : attributes()) {
    if (const std::u16string_view event =
            EventNameForAttributeName(attribute.name);
        !event.empty()) {
      SetElementAttributeEventListenerFromScriptBody(
          *this, event, attribute.name, &attribute.value);
    }
  }
}

void SVGElement::AttributeChanged(const QualifiedName& name,
                                  const std::u16string* old_value,
                                  const std::u16string* new_value) {
  Element::AttributeChanged(name, old_value, new_value);
  // Blink's SVGElement::ParseAttribute(): the event handler content
  // attributes of HTML elements.
  if (const std::u16string_view event = EventNameForAttributeName(name);
      !event.empty()) {
    SetElementAttributeEventListenerFromScriptBody(*this, event, name,
                                                   new_value);
    return;
  }
  if (synchronizing_) {
    return;
  }
  for (size_t i = 0; i < animated_values_.size(); ++i) {
    if (animated_values_[i]->ReadsAttribute(name)) {
      animated_values_[i]->AttributeChanged();
    }
  }
  SvgAttributeChanged(name);
}

SVGAnimatedPropertyBase* SVGElement::FindAnimated(std::u16string_view attribute,
                                                  SVGPairHalf half) const {
  for (size_t i = 0; i < animated_values_.size(); ++i) {
    SVGAnimatedPropertyBase* const value = animated_values_[i];
    if (value->AttributeName() == attribute && value->Half() == half) {
      return value;
    }
  }
  return nullptr;
}

SVGAnimatedString* SVGElement::AnimatedString(std::u16string_view attribute) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedString*>(value);
  }
  SVGAnimatedString* const value = SVGAnimatedString::Create(*this, attribute);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedBoolean* SVGElement::AnimatedBoolean(std::u16string_view attribute) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedBoolean*>(value);
  }
  SVGAnimatedBoolean* const value =
      SVGAnimatedBoolean::Create(*this, attribute);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedEnumeration* SVGElement::AnimatedEnumeration(
    std::u16string_view attribute,
    const SVGEnumerationMap& map,
    uint16_t initial_value) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedEnumeration*>(value);
  }
  SVGAnimatedEnumeration* const value =
      SVGAnimatedEnumeration::Create(*this, attribute, map, initial_value);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedInteger* SVGElement::AnimatedInteger(std::u16string_view attribute,
                                                int32_t initial_value) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedInteger*>(value);
  }
  SVGAnimatedInteger* const value =
      SVGAnimatedInteger::Create(*this, attribute, initial_value);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedInteger* SVGElement::AnimatedOrder(SVGPairHalf half) {
  if (SVGAnimatedPropertyBase* const value = FindAnimated(u"order", half)) {
    return static_cast<SVGAnimatedInteger*>(value);
  }
  // Blink's SVGAnimatedOrder: 3 by 3 until the attribute says otherwise.
  constexpr int32_t kInitialOrder = 3;
  SVGAnimatedInteger* const first = SVGAnimatedInteger::CreateOrderHalf(
      *this, SVGPairHalf::kFirst, kInitialOrder);
  SVGAnimatedInteger* const second = SVGAnimatedInteger::CreateOrderHalf(
      *this, SVGPairHalf::kSecond, kInitialOrder);
  first->SetOtherHalf(*second);
  second->SetOtherHalf(*first);
  animated_values_.push_back(first);
  animated_values_.push_back(second);
  return half == SVGPairHalf::kFirst ? first : second;
}

SVGAnimatedNumber* SVGElement::AnimatedNumber(
    std::u16string_view attribute,
    float initial_value,
    SVGAnimatedNumber::Syntax syntax) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedNumber*>(value);
  }
  SVGAnimatedNumber* const value =
      SVGAnimatedNumber::Create(*this, attribute, initial_value, syntax);
  animated_values_.push_back(value);
  return value;
}

SVGAnimatedNumber* SVGElement::AnimatedNumberHalf(std::u16string_view attribute,
                                                  SVGPairHalf half,
                                                  float initial_value) {
  if (SVGAnimatedPropertyBase* const value = FindAnimated(attribute, half)) {
    return static_cast<SVGAnimatedNumber*>(value);
  }
  SVGAnimatedNumber* const first = SVGAnimatedNumber::CreateHalf(
      *this, attribute, SVGPairHalf::kFirst, initial_value);
  SVGAnimatedNumber* const second = SVGAnimatedNumber::CreateHalf(
      *this, attribute, SVGPairHalf::kSecond, initial_value);
  first->SetOtherHalf(*second);
  second->SetOtherHalf(*first);
  animated_values_.push_back(first);
  animated_values_.push_back(second);
  return half == SVGPairHalf::kFirst ? first : second;
}

SVGAnimatedLength* SVGElement::AnimatedLength(
    std::u16string_view attribute,
    SVGLengthMode mode,
    SVGAnimatedLength::Initial initial,
    bool text_length) {
  if (SVGAnimatedPropertyBase* const value =
          FindAnimated(attribute, SVGPairHalf::kNone)) {
    return static_cast<SVGAnimatedLength*>(value);
  }
  SVGAnimatedLength* const value =
      SVGAnimatedLength::Create(*this, attribute, mode, initial, text_length);
  animated_values_.push_back(value);
  return value;
}

Element::FocusableState SVGElement::SupportsFocus() const {
  return FocusableState::kNotFocusable;
}

bool SVGElement::HasFocusEventListeners() const {
  return HasEventListeners(u"focusin") || HasEventListeners(u"focusout") ||
         HasEventListeners(u"focus") || HasEventListeners(u"blur");
}

}  // namespace mitto
