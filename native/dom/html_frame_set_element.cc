// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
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

#include "mitto/dom/html_frame_set_element.h"

#include <algorithm>

#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_frame_set_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_handler_attributes.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/style_version.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

constexpr int kDefaultBorderThicknessPx = 6;

const HTMLFrameSetElement* ToFrameSet(const Node* node) {
  return node && node->IsElementNode() &&
                 static_cast<const Element*>(node)->HasHTMLTagName(u"frameset")
             ? static_cast<const HTMLFrameSetElement*>(node)
             : nullptr;
}

void SetFrameSetNeedsLayout(const HTMLFrameSetElement& frame_set) {
  if (LayoutObject* const box = frame_set.GetLayoutObject()) {
    box->SetNeedsLayout();
  }
}

}  // namespace

// static
HTMLFrameSetElement* HTMLFrameSetElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLFrameSetElement>(document);
}

HTMLFrameSetElement::HTMLFrameSetElement(Document& document)
    : HTMLElement(document, u"frameset") {}

HTMLFrameSetElement::~HTMLFrameSetElement() = default;

const bindings::WrapperTypeInfo* HTMLFrameSetElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLFrameSetElement::kWrapperTypeInfo;
}

void HTMLFrameSetElement::AttributeChanged(const QualifiedName& name,
                                           const std::u16string* old_value,
                                           const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (!ParseLayoutAttribute(name, new_value)) {
    return;
  }
  SetFrameSetNeedsLayout(*this);
  // `border` counts for those in it too, but Blink lays those out again only if
  // they get another size.
  if (name.local_name == u"frameborder") {
    for (const Node* node = NodeTraversal::Next(*this, this); node;
         node = NodeTraversal::Next(*node, this)) {
      if (const HTMLFrameSetElement* const frame_set = ToFrameSet(node)) {
        SetFrameSetNeedsLayout(*frame_set);
      }
    }
  }
  RunStyleChangeCallbacks();
}

Node::InsertionNotificationRequest HTMLFrameSetElement::InsertedInto(
    Node& insertion_point) {
  if (insertion_point.IsConnected() && GetDocument().DefaultView()) {
    GetDocument().WillInsertBody();
  }
  return HTMLElement::InsertedInto(insertion_point);
}

size_t HTMLFrameSetElement::TotalRows() const {
  return std::max<size_t>(1, row_lengths_.size());
}

size_t HTMLFrameSetElement::TotalColumns() const {
  return std::max<size_t>(1, column_lengths_.size());
}

int HTMLFrameSetElement::Border(const ComputedStyle& style) const {
  if (!HasFrameBorder()) {
    return 0;
  }
  if (border_) {
    return *border_ == 0 ? 0
                         : std::max(base::saturated_cast<int>(
                                        *border_ * style.EffectiveZoom()),
                                    1);
  }
  if (const HTMLFrameSetElement* const parent = ParentFrameSet()) {
    return parent->Border(style);
  }
  return base::saturated_cast<int>(kDefaultBorderThicknessPx *
                                   style.EffectiveZoom());
}

void HTMLFrameSetElement::DidCloneAttributes() {
  for (const Attribute& attribute : attributes()) {
    ParseLayoutAttribute(attribute.name, &attribute.value);
  }
  HTMLElement::DidCloneAttributes();
}

std::u16string_view HTMLFrameSetElement::WindowEventNameForAttributeName(
    const QualifiedName& name) const {
  return FrameSetWindowEventNameForAttributeName(name);
}

bool HTMLFrameSetElement::ParseLayoutAttribute(const QualifiedName& name,
                                               const std::u16string* value) {
  if (name.namespace_uri) {
    return false;
  }
  if (name.local_name == u"rows" || name.local_name == u"cols") {
    // Without the attribute it keeps the rows or columns that it had.
    if (value) {
      (name.local_name == u"rows" ? row_lengths_ : column_lengths_) =
          ParseListOfDimensions(*value);
    }
    return true;
  }
  if (name.local_name == u"border") {
    border_ = value ? std::optional(ParseHTMLInteger(*value).value_or(0))
                    : std::nullopt;
    return true;
  }
  if (name.local_name == u"frameborder") {
    if (!value) {
      frameborder_.reset();
    } else if (*value == u"0" ||
               base::EqualsCaseInsensitiveASCII(*value, u"no")) {
      frameborder_ = false;
    } else if (*value == u"1" ||
               base::EqualsCaseInsensitiveASCII(*value, u"yes")) {
      frameborder_ = true;
    }
    return true;
  }
  return false;
}

bool HTMLFrameSetElement::HasFrameBorder() const {
  if (frameborder_) {
    return *frameborder_;
  }
  const HTMLFrameSetElement* const parent = ParentFrameSet();
  return !parent || parent->HasFrameBorder();
}

const HTMLFrameSetElement* HTMLFrameSetElement::ParentFrameSet() const {
  return ToFrameSet(ParentNode());
}

}  // namespace mitto
