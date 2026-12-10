// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/viewport.h"

#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_viewport.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

// static
Viewport* Viewport::Create(const PageStart& start, Window* window) {
  return bindings::MakeGarbageCollected<Viewport>(start, window);
}

// static
bindings::ScriptWrappable* Viewport::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  PageStart start;
  start.viewport_width = 0;
  start.viewport_height = 0;
  return bindings::MakeForKnownGap<Viewport>(
      info, bindings::V8Viewport::kWrapperTypeInfo, start, nullptr);
}

Viewport::Viewport(const PageStart& start, Window* window)
    : width_(start.viewport_width),
      height_(start.viewport_height),
      window_(window) {}

Viewport::~Viewport() = default;

const bindings::WrapperTypeInfo* Viewport::GetWrapperTypeInfo() const {
  return &bindings::V8Viewport::kWrapperTypeInfo;
}

void Viewport::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
}

// The widget's one segment, its whole size in DIPs at the page's zoom of 1,
// which DOMViewport::segments() scales into the page's coordinates, for the
// outermost main frame alone.
v8::Local<v8::Value> Viewport::Segments() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (window_ && (window_->IsInFrame() || window_->Closed())) {
    return v8::Null(isolate);
  }
  return FrozenArray(
      isolate,
      {bindings::ToV8(isolate, DOMRect::Create(0, 0, width_, height_))});
}

}  // namespace mitto
