// Copyright (C) 2009, 2011, 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_all_collection.h"

#include <algorithm>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_html_all_collection.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/node_lists_node_data.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

// static
HTMLAllCollection* HTMLAllCollection::Create(Document* document) {
  return bindings::MakeGarbageCollected<HTMLAllCollection>(document);
}

// static
bindings::ScriptWrappable* HTMLAllCollection::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<HTMLAllCollection>(
      info, bindings::V8HTMLAllCollection::kWrapperTypeInfo, nullptr);
}

HTMLAllCollection::HTMLAllCollection(Document* document)
    : document_(document) {}

HTMLAllCollection::~HTMLAllCollection() = default;

const bindings::WrapperTypeInfo* HTMLAllCollection::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLAllCollection::kWrapperTypeInfo;
}

void HTMLAllCollection::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(document_);
}

uint32_t HTMLAllCollection::Length() const {
  uint32_t length = 0;
  for (Node* node = document_ ? document_->FirstChild() : nullptr; node;
       node = node->NextInTree(document_.Get())) {
    if (node->IsElementNode()) {
      ++length;
    }
  }
  return length;
}

Element* HTMLAllCollection::AnonymousIndexedGetter(uint32_t index) const {
  for (Node* node = document_ ? document_->FirstChild() : nullptr; node;
       node = node->NextInTree(document_.Get())) {
    if (node->IsElementNode() && index-- == 0) {
      return static_cast<Element*>(node);
    }
  }
  return nullptr;
}

// Blink's NamedGetter(), over the document's cached DocumentAllNameCollection.
bindings::ScriptWrappable* HTMLAllCollection::NamedGetter(
    const std::u16string& name) const {
  if (!document_) {
    return nullptr;
  }
  HTMLCollection* const items = document_->EnsureNodeLists().NamedItems(
      *document_, HTMLCollection::Type::kDocumentAllNamedItems, name);
  switch (items->Length()) {
    case 0:
      return nullptr;
    case 1:
      return items->Item(0);
    default:
      return items;
  }
}

bindings::ScriptWrappable* HTMLAllCollection::Item(
    const std::optional<v8::Local<v8::Value>>& name_or_index,
    bindings::ExceptionState& exception_state) const {
  // The HTML Standard's item(): null when nameOrIndex was not given, which an
  // undefined optional argument is not either.
  if (!name_or_index || (*name_or_index)->IsUndefined()) {
    return nullptr;
  }
  v8::Isolate* const isolate = exception_state.GetIsolate();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Value> value = *name_or_index;
  v8::Local<v8::Uint32> index;
  if (value->ToArrayIndex(context).ToLocal(&index)) {
    return AnonymousIndexedGetter(index->Value());
  }
  std::u16string name;
  if (!bindings::FromV8String(isolate, value, &name)) {
    return nullptr;
  }
  return NamedGetter(name);
}

std::vector<std::u16string> HTMLAllCollection::NamedPropertyEnumerator() const {
  std::vector<std::u16string> names;
  const auto add = [&names](const std::u16string* name) {
    if (name && !name->empty() &&
        std::find(names.begin(), names.end(), *name) == names.end()) {
      names.push_back(*name);
    }
  };
  for (Node* node = document_ ? document_->FirstChild() : nullptr; node;
       node = node->NextInTree(document_.Get())) {
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& element = static_cast<const Element&>(*node);
    add(element.FindAttribute(u"id"));
    if (IsAllNamedElement(element)) {
      add(element.FindAttribute(u"name"));
    }
  }
  return names;
}

bool HTMLAllCollection::NamedPropertyQuery(const std::u16string& name) const {
  return NamedGetter(name) != nullptr;
}

}  // namespace mitto
