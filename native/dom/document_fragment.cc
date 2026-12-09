// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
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

#include "mitto/dom/document_fragment.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_document_fragment.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
DocumentFragment* DocumentFragment::Create() {
  return Create(Window::Current().GetDocument());
}

// static
DocumentFragment* DocumentFragment::Create(Document& document) {
  return bindings::MakeGarbageCollected<DocumentFragment>(document);
}

DocumentFragment::DocumentFragment(Document& document) : Node(&document) {}

const bindings::WrapperTypeInfo* DocumentFragment::GetWrapperTypeInfo() const {
  return &bindings::V8DocumentFragment::kWrapperTypeInfo;
}

void DocumentFragment::Trace(cppgc::Visitor* visitor) const {
  Node::Trace(visitor);
  visitor->Trace(host_);
}

Element* DocumentFragment::GetElementById(const std::u16string& id) const {
  if (id.empty()) {
    return nullptr;
  }
  for (Node* node = FirstChild(); node; node = node->NextInTree(this)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    if (const std::u16string* value = element->FindAttribute(u"id");
        value && *value == id) {
      return element;
    }
  }
  return nullptr;
}

uint16_t DocumentFragment::GetNodeType() const {
  return kDocumentFragmentNode;
}

std::u16string DocumentFragment::NodeName() const {
  return u"#document-fragment";
}

Node* DocumentFragment::CloneWithoutChildren(Document& document) const {
  return Create(document);
}

}  // namespace mitto
