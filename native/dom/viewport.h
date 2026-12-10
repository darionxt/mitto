// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Viewport's Viewport, the window's viewport: its segments are the one of
// a window on one display, which is the whole viewport, a new array of a new
// DOMRect on each read, as Blink makes them, and null in a frame or a window
// that has none.
//
// Upstream: third_party/blink/renderer/core/frame/dom_viewport.cc

#ifndef MITTO_DOM_VIEWPORT_H_
#define MITTO_DOM_VIEWPORT_H_

#include "mitto/bindings/script_wrappable.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class Window;

class Viewport final : public bindings::ScriptWrappable {
 public:
  static Viewport* Create(const PageStart& start, Window* window);
  // One of no size, for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  Viewport(const PageStart& start, Window* window);
  ~Viewport() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Value> Segments() const;

 private:
  const int width_;
  const int height_;
  // Its window, or none for one that a Known Gap gives.
  cppgc::Member<Window> window_;
};

}  // namespace mitto

#endif  // MITTO_DOM_VIEWPORT_H_
