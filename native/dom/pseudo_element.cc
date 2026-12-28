// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004-2011, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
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
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.h
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element_data.h
// Upstream: third_party/blink/renderer/core/dom/node.h
// Upstream: third_party/blink/renderer/core/layout/generated_children.h
// Upstream: third_party/blink/renderer/core/style/content_data.cc

#include "mitto/dom/pseudo_element.h"

#include <algorithm>
#include <optional>
#include <string>
#include <variant>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_counter.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_image_resource_style_image.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_quote.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/content_data.h"
#include "mitto/style/length.h"
#include "mitto/style/style_image.h"

namespace mitto {

namespace {

// StyleImage::IsGeneratedImage(): one that nothing loads for.
bool IsGeneratedImage(const CssValue& value) {
  return !CssUriValue::Is(value) && !CssImageSetValue::Is(value) &&
         !CssCrossfadeValue::Is(value);
}

// ContentData::CreateLayoutObject(), for a box of `style`. `is_first` says
// whether no other item comes before.
LayoutObject& CreateLayoutObjectFor(const ContentData::Item& item,
                                    bool is_first,
                                    Document& document,
                                    const ComputedStyle& style) {
  if (const auto* const text = std::get_if<std::u16string>(&item)) {
    return *LayoutText::CreateAnonymous(document, base::WrapRefCounted(&style),
                                        *text);
  }
  if (const auto* const quote = std::get_if<CssValueId>(&item)) {
    auto* const box =
        bindings::MakeGarbageCollected<LayoutQuote>(document, *quote);
    // Quotes are also LayoutInline, so we need to create an inherited style to
    // avoid getting an inline with positioning or an invalid display.
    box->SetStyle(CreateAnonymousStyle(style, EDisplay::kInline));
    return *box;
  }
  if (const auto* const image = std::get_if<ContentData::Image>(&item)) {
    // An image must inherit the style, so that the width and the height of the
    // pseudo-element don't change its size.
    auto* const box = LayoutImage::CreateAnonymous(document);
    ComputedStyleBuilder builder(
        *CreateAnonymousStyle(style, EDisplay::kInline));
    if (IsGeneratedImage((*image)->Value())) {
      builder.SetWidth(Length::Percent(100));
      builder.SetHeight(Length::Percent(100));
    }
    box->SetStyle(builder.BuildStyle());
    // LayoutObject::UpdateImageObservers(): the pseudo-element's own box
    // observes an image that its content starts with.
    box->SetImageResource(
        bindings::MakeGarbageCollected<LayoutImageResourceStyleImage>(
            *image, /*is_observed=*/is_first));
    return *box;
  }
  // BoxTree::UpdateCounters() gives it its text.
  auto* const box = bindings::MakeGarbageCollected<LayoutCounter>(
      document, std::get<ContentData::Counter>(item));
  box->SetStyle(base::WrapRefCounted(&style));
  return *box;
}

}  // namespace

std::u16string_view PseudoElementTagName(PseudoId pseudo_id) {
  switch (pseudo_id) {
    case kPseudoIdCheckMark:
      return u"::checkmark";
    case kPseudoIdBefore:
      return u"::before";
    case kPseudoIdAfter:
      return u"::after";
    case kPseudoIdFirstLetter:
      return u"::first-letter";
    case kPseudoIdMarker:
      return u"::marker";
    case kPseudoIdPickerIcon:
      return u"::picker-icon";
    case kPseudoIdBackdrop:
      return u"::backdrop";
    case kPseudoIdScrollMarker:
      return u"::scroll-marker";
    case kPseudoIdViewTransition:
      return u"::view-transition";
    case kPseudoIdViewTransitionGroup:
      return u"::view-transition-group";
    case kPseudoIdViewTransitionImagePair:
      return u"::view-transition-image-pair";
    case kPseudoIdViewTransitionOld:
      return u"::view-transition-old";
    case kPseudoIdViewTransitionNew:
      return u"::view-transition-new";
    default:
      NOTREACHED();
  }
}

PseudoElement::PseudoElement(Element& originating_element, PseudoId pseudo_id)
    : Element(originating_element.GetDocument(),
              /*namespace_uri=*/std::nullopt,
              /*prefix=*/std::nullopt,
              std::u16string(PseudoElementTagName(pseudo_id))),
      pseudo_id_(pseudo_id) {
  BoxState().parent = &originating_element;
}

PseudoId PseudoElement::GetPseudoId() const {
  return pseudo_id_;
}

scoped_refptr<const ComputedStyle> PseudoElement::LayoutStyle(
    const ComputedStyle& style) const {
  if (style.Display() != EDisplay::kContents) {
    return base::WrapRefCounted(&style);
  }
  // AdjustedLayoutStyle().
  ComputedStyleBuilder builder(*CreateAnonymousStyle(style, EDisplay::kInline));
  builder.SetContent(base::WrapRefCounted(style.Content()));
  builder.SetStyleType(pseudo_id_);
  return builder.BuildStyle();
}

void PseudoElement::AttachContent() {
  // Its box holds a part of a text, or nothing.
  if (pseudo_id_ == kPseudoIdFirstLetter || pseudo_id_ == kPseudoIdBackdrop) {
    return;
  }
  LayoutObject& box = *GetLayoutObject();
  const ComputedStyle& style = box.Style();
  const ContentData* const content = style.Content();
  if (pseudo_id_ == kPseudoIdMarker && !content) {
    return;
  }
  DCHECK(content);
  DCHECK(!content->IsNone());
  for (const ContentData::Item& item : content->GetItems()) {
    LayoutObject& child = CreateLayoutObjectFor(
        item, /*is_first=*/&item == &content->GetItems().front(), GetDocument(),
        style);
    if (box.IsChildAllowed(&child, style)) {
      box.AddChild(&child);
    } else {
      child.Destroy();
    }
  }
}

bool PseudoElement::HasCounters() const {
  const LayoutObject* const box = GetLayoutObject();
  if (!box || pseudo_id_ == kPseudoIdBackdrop) {
    return false;
  }
  const ContentData* const content = box->Style().Content();
  if (content &&
      std::ranges::any_of(
          content->AltItems(), [](const ContentData::Item& item) {
            return std::holds_alternative<ContentData::Counter>(item);
          })) {
    return true;
  }
  for (const LayoutObject* child = box->NextInPreOrder(box); child;
       child = child->NextInPreOrder(box)) {
    if (IsA<LayoutCounter>(child)) {
      return true;
    }
  }
  return false;
}

PseudoElementData::PseudoElementData() = default;

PseudoElementData::~PseudoElementData() = default;

void PseudoElementData::Trace(cppgc::Visitor* visitor) const {
  for (const cppgc::Member<PseudoElement>& element : elements_) {
    visitor->Trace(element);
  }
  visitor->Trace(first_letter_);
}

PseudoElement* PseudoElementData::Get(PseudoId pseudo_id) const {
  if (pseudo_id == kPseudoIdFirstLetter) {
    return first_letter_.Get();
  }
  const auto it = std::ranges::find(kElementChildPseudoOrder, pseudo_id);
  return it == kElementChildPseudoOrder.end()
             ? nullptr
             : elements_[it - kElementChildPseudoOrder.begin()].Get();
}

void PseudoElementData::Set(PseudoId pseudo_id, PseudoElement* pseudo_element) {
  if (pseudo_id == kPseudoIdFirstLetter) {
    first_letter_ = pseudo_element;
    return;
  }
  const auto it = std::ranges::find(kElementChildPseudoOrder, pseudo_id);
  CHECK(it != kElementChildPseudoOrder.end());
  elements_[it - kElementChildPseudoOrder.begin()] = pseudo_element;
}

bool CanHaveGeneratedChildren(const LayoutObject& layout_object) {
  // FIXME: LayoutMedia::layout makes assumptions about what children are
  // allowed so we can't support generated content.
  if (const Element* const element = layout_object.GetElement()) {
    if (element->HasHTMLTagName(u"textarea")) {
      return false;
    }
    if (element->HasHTMLTagName(u"input")) {
      const auto& input = static_cast<const HTMLInputElement&>(*element);
      if (input.IsTextControl() || input.GetInputType().IsButton()) {
        return false;
      }
    }
    if (element->HasHTMLTagName(u"select") &&
        static_cast<const HTMLSelectElement*>(element)->UsesMenuList()) {
      // appearance:base-select <select>s should be allowed to have ::after etc.
      return layout_object.Style().InBaseAppearance();
    }
  }
  return layout_object.CanHaveChildren();
}

}  // namespace mitto
