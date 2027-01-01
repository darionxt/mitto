// Copyright (C) 2011 Google Inc. All Rights Reserved.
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
//
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc

#include "mitto/dom/adopted_style_sheet_list.h"

#include "mitto/bindings/exception_messages.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_style_sheet.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/document.h"
#include "mitto/dom/node.h"

namespace mitto {

AdoptedStyleSheetList::AdoptedStyleSheetList(Node& tree_root)
    : tree_root_(&tree_root) {}

AdoptedStyleSheetList::~AdoptedStyleSheetList() = default;

void AdoptedStyleSheetList::Trace(cppgc::Visitor* visitor) const {
  ObservableArray::Trace(visitor);
  visitor->Trace(tree_root_);
  visitor->Trace(sheets_);
}

void AdoptedStyleSheetList::Assign(const std::vector<CSSStyleSheet*>& sheets,
                                   bindings::ExceptionState& exception_state) {
  Clear();
  for (CSSStyleSheet* const sheet : sheets) {
    if (!Adopt(*sheet, exception_state)) {
      return;
    }
    sheets_.push_back(sheet);
  }
}

void AdoptedStyleSheetList::Clear() {
  SetLength(0);
}

uint32_t AdoptedStyleSheetList::Size() const {
  return static_cast<uint32_t>(sheets_.size());
}

v8::Local<v8::Value> AdoptedStyleSheetList::ElementToV8(v8::Isolate* isolate,
                                                        uint32_t index) {
  return bindings::ToV8(isolate, sheets_[index]);
}

void AdoptedStyleSheetList::SetElement(
    uint32_t index,
    v8::Local<v8::Value> value,
    bindings::ExceptionState& exception_state) {
  CSSStyleSheet* const sheet = bindings::ToWrappableOf<CSSStyleSheet>(
      exception_state.GetIsolate(), bindings::V8CSSStyleSheet::kWrapperTypeInfo,
      value);
  if (!sheet) {
    exception_state.ThrowTypeError(
        bindings::ExceptionMessages::FailedToConvertJSValue("CSSStyleSheet"));
    return;
  }
  const bool is_new = index == sheets_.size();
  if (!is_new) {
    sheets_[index]->WasRemovedFromTree(*tree_root_);
  }
  // As in Chrome, a sheet that is refused leaves the one that it was to
  // replace in the list, though that tells the tree no more of its changes.
  if (!Adopt(*sheet, exception_state)) {
    return;
  }
  if (is_new) {
    sheets_.push_back(sheet);
  } else {
    sheets_.set(index, sheet);
  }
}

void AdoptedStyleSheetList::RemoveLastElement() {
  sheets_.back()->WasRemovedFromTree(*tree_root_);
  sheets_.pop_back();
}

bool AdoptedStyleSheetList::Adopt(CSSStyleSheet& sheet,
                                  bindings::ExceptionState& exception_state) {
  const Document* const document = sheet.ConstructorDocument();
  if (!document) {
    exception_state.ThrowDOMException(
        "NotAllowedError", "Can't adopt non-constructed stylesheets.");
    return false;
  }
  if (document != &tree_root_->GetDocument()) {
    exception_state.ThrowDOMException("NotAllowedError",
                                      "Sharing constructed stylesheets in "
                                      "multiple documents is not allowed");
    return false;
  }
  sheet.WasAdoptedByTree(*tree_root_);
  return true;
}

}  // namespace mitto
