// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resize_observer_entry.h"

#include <optional>
#include <string_view>

#include "base/check.h"
#include "mitto/bindings/v8_resize_observer_entry.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/resize_observer_size.h"
#include "mitto/dom/resize_observer_utilities.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/svg_element.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

ResizeObserverSize* SizeOf(ResizeObserverBoxOptions box_option,
                           const LayoutBox& layout_box) {
  const gfx::SizeF size =
      ComputeZoomAdjustedBox(box_option, layout_box, layout_box.Style());
  return bindings::MakeGarbageCollected<ResizeObserverSize>(size.width(),
                                                            size.height());
}

// Reports a Known Gap where the sizes of `target` may not be Chrome's.
void ReportIfKnownGapOfSizes(const Element& target) {
  constexpr std::string_view kMember = "ResizeObserver.prototype.observe";
  if (const LayoutObject* const layout_object = target.GetLayoutObject()) {
    ReportIfStandInLayout(*layout_object->View(), kMember);
  }
  if (IsSVGElement(&target) &&
      !IsOutermostSVGSVGElement(static_cast<const SVGElement&>(target)) &&
      HasKnownGapOfSVGBounds(target)) {
    ReportKnownGapOfGeometry(kMember);
  }
}

}  // namespace

void ResizeObserverEntry::SizeArray::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(size);
  visitor->Trace(array);
}

v8::Local<v8::Value> ResizeObserverEntry::SizeArray::ToV8() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (array.IsEmpty()) {
    array.Reset(isolate, FrozenArray(isolate, {size->ToV8(isolate)}));
  }
  return array.Get(isolate);
}

ResizeObserverEntry::ResizeObserverEntry(Element& target) : target_(&target) {
  ReportIfKnownGapOfSizes(target);
  if (const LayoutObject* const layout_object = target.GetLayoutObject()) {
    if (layout_object->IsSVGChild()) {
      PopulateFromSVGChild(*layout_object);
    } else if (const auto* const layout_box =
                   DynamicTo<LayoutBox>(layout_object)) {
      PopulateFromLayoutBox(*layout_box);
    }
  }
  if (content_rect_) {
    return;
  }
  content_rect_ = DOMRectReadOnly::Create(0, 0, 0, 0);
  for (SizeArray* const sizes : {&content_box_size_, &border_box_size_,
                                 &device_pixel_content_box_size_}) {
    sizes->size = bindings::MakeGarbageCollected<ResizeObserverSize>(0, 0);
  }
}

ResizeObserverEntry::~ResizeObserverEntry() = default;

const bindings::WrapperTypeInfo* ResizeObserverEntry::GetWrapperTypeInfo()
    const {
  return &bindings::V8ResizeObserverEntry::kWrapperTypeInfo;
}

void ResizeObserverEntry::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(target_);
  visitor->Trace(content_rect_);
  visitor->Trace(content_box_size_);
  visitor->Trace(border_box_size_);
  visitor->Trace(device_pixel_content_box_size_);
}

v8::Local<v8::Value> ResizeObserverEntry::ContentBoxSize() {
  return content_box_size_.ToV8();
}

v8::Local<v8::Value> ResizeObserverEntry::BorderBoxSize() {
  return border_box_size_.ToV8();
}

v8::Local<v8::Value> ResizeObserverEntry::DevicePixelContentBoxSize() {
  return device_pixel_content_box_size_.ToV8();
}

void ResizeObserverEntry::PopulateFromLayoutBox(const LayoutBox& layout_box) {
  const gfx::RectF content_rect = ZoomAdjustedPhysicalRect(
      PhysicalRect(layout_box.PaddingOutsets().Offset(),
                   PhysicalContentBoxRect(layout_box).size),
      layout_box.Style());
  content_rect_ =
      DOMRectReadOnly::Create(content_rect.x(), content_rect.y(),
                              content_rect.width(), content_rect.height());
  content_box_size_.size =
      SizeOf(ResizeObserverBoxOptions::kContentBox, layout_box);
  border_box_size_.size =
      SizeOf(ResizeObserverBoxOptions::kBorderBox, layout_box);
  device_pixel_content_box_size_.size =
      SizeOf(ResizeObserverBoxOptions::kDevicePixelContentBox, layout_box);
}

void ResizeObserverEntry::PopulateFromSVGChild(
    const LayoutObject& layout_object) {
  DCHECK(layout_object.IsSVGChild());
  const std::optional<gfx::SizeF> size = ComputeZoomAdjustedSVGBox(
      ResizeObserverBoxOptions::kContentBox, layout_object);
  if (!size) {
    return;
  }
  content_rect_ = DOMRectReadOnly::Create(0, 0, size->width(), size->height());
  // Both have the same object in Blink too.
  auto* const box = bindings::MakeGarbageCollected<ResizeObserverSize>(
      size->width(), size->height());
  content_box_size_.size = box;
  border_box_size_.size = box;
  const gfx::SizeF pixels =
      ComputeZoomAdjustedSVGBox(
          ResizeObserverBoxOptions::kDevicePixelContentBox, layout_object)
          .value_or(gfx::SizeF());
  device_pixel_content_box_size_.size =
      bindings::MakeGarbageCollected<ResizeObserverSize>(pixels.width(),
                                                         pixels.height());
}

}  // namespace mitto
