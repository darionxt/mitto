// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/window_properties.h"

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

WindowProperties::WindowProperties() = default;
WindowProperties::~WindowProperties() = default;

v8::Local<v8::Value> WindowProperties::ChildFrameNamed(
    const std::u16string& name) {
  // Window is the only class that inherits from this one. The embedder sets
  // properties of a new context's window before it has its document.
  Window* const window = static_cast<Window*>(this);
  if (!window->HasDocument()) {
    return v8::Local<v8::Value>();
  }
  // The document-tree child navigable target name property set: the child
  // frame of that name, unless this window's origin may not access its
  // document's and the name is not its element's name attribute. Blink
  // compares the origins of the two frames as the current window's process
  // has them, where a frame of another process has no domain.
  if (Frame* const frame = window->GetFrame()) {
    if (Frame* const child = frame->ScopedChild(name)) {
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      const Window* const current =
          Window::From(isolate, isolate->GetCurrentContext());
      Window* const child_window = child->DomWindow();
      HTMLFrameOwnerElement* const owner = child->Owner();
      const std::u16string* const owner_name =
          owner ? owner->FindAttribute(u"name") : nullptr;
      if (child_window &&
          (Window::CanAccessFrame(*window, *child_window,
                                  current ? *current : *window) ||
           (owner_name && *owner_name == name))) {
        return child_window->ToV8(isolate);
      }
    }
  }
  return v8::Local<v8::Value>();
}

v8::Local<v8::Value> WindowProperties::AnonymousNamedGetter(
    const std::u16string& name) {
  Window* const window = static_cast<Window*>(this);
  if (!window->HasDocument()) {
    return v8::Local<v8::Value>();
  }
  // The child frames first.
  const v8::Local<v8::Value> child = ChildFrameNamed(name);
  if (!child.IsEmpty()) {
    return child;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  Document& document = window->GetDocument();
  // BindingSecurity::ShouldAllowAccessTo() of the current window, which V8
  // let through on a security token that the two share: one that it refuses
  // has a domain that document.domain set, which the other's document.open()
  // aliasing gave it after their tokens were made.
  if (Window* const current =
          Window::From(isolate, isolate->GetCurrentContext());
      current && current != window &&
      (document.DomainSetInDom() ||
       (current->HasDocument() && current->GetDocument().DomainSetInDom())) &&
      !(current->HasDocument() && Window::CanAccess(*current, *window))) {
    return v8::Local<v8::Value>();
  }
  if (!document.IsHTMLDocument()) {
    return v8::Local<v8::Value>();
  }
  const bool has_named_item = document.HasNamedItem(name);
  const bool has_id_item = document.HasElementWithId(name);
  if (!has_named_item && !has_id_item) {
    return v8::Local<v8::Value>();
  }
  if (!has_named_item && !document.ContainsMultipleElementsWithId(name)) {
    if (Element* const element = document.GetElementById(name)) {
      return element->ToV8(isolate);
    }
    return v8::Local<v8::Value>();
  }
  HTMLCollection* const items = document.WindowNamedItems(name);
  const uint32_t length = items->Length();
  if (length == 0) {
    return v8::Local<v8::Value>();
  }
  if (length == 1) {
    return items->Item(0)->ToV8(isolate);
  }
  return items->ToV8(isolate);
}

}  // namespace mitto
