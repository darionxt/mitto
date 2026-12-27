// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2010 Apple Inc. All rights reserved.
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
//
// Upstream: third_party/blink/renderer/core/html/forms/html_data_list_element.cc

#include "mitto/dom/html_data_list_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_data_list_element.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/id_target_observer.h"

namespace mitto {

// static
HTMLDataListElement* HTMLDataListElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLDataListElement>(document);
}

HTMLDataListElement::HTMLDataListElement(Document& document)
    : HTMLElement(document, u"datalist") {}

HTMLDataListElement::~HTMLDataListElement() = default;

const bindings::WrapperTypeInfo* HTMLDataListElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLDataListElement::kWrapperTypeInfo;
}

void HTMLDataListElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(options_);
}

HTMLCollection* HTMLDataListElement::Options() {
  if (!options_) {
    options_ =
        HTMLCollection::Create(this, HTMLCollection::Type::kDataListOptions);
  }
  return options_.Get();
}

void HTMLDataListElement::OptionElementChildrenChanged() {
  const std::u16string* const id = FindAttribute(u"id");
  // Only connected elements observe an ID.
  if (!id || !IsConnected()) {
    return;
  }
  if (IdTargetObserverRegistry* const registry = IdTargetObserverRegistry::Of(
          EventPath::TreeScopeRootOf(*this), /*create=*/false)) {
    registry->NotifyObservers(*id);
  }
}

void HTMLDataListElement::ChildrenChanged(ChildrenChangeType type,
                                          Node& child,
                                          bool by_parser) {
  HTMLElement::ChildrenChanged(type, child, by_parser);
  if (!by_parser) {
    OptionElementChildrenChanged();
  }
}

void HTMLDataListElement::AfterFinishParsingChildren() {
  HTMLElement::AfterFinishParsingChildren();
  OptionElementChildrenChanged();
}

}  // namespace mitto
