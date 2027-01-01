// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Resize Observer's ResizeObserverEntry: an observed element and how large
// its boxes are, as they are when the entry is made.
//
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_entry.h
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_entry.cc

#ifndef MITTO_DOM_RESIZE_OBSERVER_ENTRY_H_
#define MITTO_DOM_RESIZE_OBSERVER_ENTRY_H_

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class DOMRectReadOnly;
class Element;
class LayoutBox;
class LayoutObject;
class ResizeObserverSize;

class ResizeObserverEntry final : public bindings::ScriptWrappable {
 public:
  // The boxes of the document of `target` are up to date.
  explicit ResizeObserverEntry(Element& target);
  ~ResizeObserverEntry() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. Each of the sizes is a FrozenArray of one,
  // the same at each read.
  Element* Target() const { return target_.Get(); }
  DOMRectReadOnly* ContentRect() const { return content_rect_.Get(); }
  v8::Local<v8::Value> ContentBoxSize();
  v8::Local<v8::Value> BorderBoxSize();
  v8::Local<v8::Value> DevicePixelContentBoxSize();

 private:
  // One FrozenArray<ResizeObserverSize>, which its first read makes.
  struct SizeArray {
    CPPGC_DISALLOW_NEW();

   public:
    void Trace(cppgc::Visitor* visitor) const;
    v8::Local<v8::Value> ToV8();

    cppgc::Member<ResizeObserverSize> size;
    v8::TracedReference<v8::Value> array;
  };

  void PopulateFromLayoutBox(const LayoutBox& layout_box);
  void PopulateFromSVGChild(const LayoutObject& layout_object);

  const cppgc::Member<Element> target_;
  cppgc::Member<DOMRectReadOnly> content_rect_;
  SizeArray content_box_size_;
  SizeArray border_box_size_;
  SizeArray device_pixel_content_box_size_;
};

}  // namespace mitto

#endif  // MITTO_DOM_RESIZE_OBSERVER_ENTRY_H_
