// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_rect_list.h"

#include "mitto/bindings/v8_dom_rect_list.h"

namespace mitto {

DOMRectList::DOMRectList() = default;

DOMRectList::DOMRectList(const std::vector<gfx::RectF>& rects) {
  for (const gfx::RectF& rect : rects) {
    list_.push_back(DOMRect::FromRectF(rect));
  }
}

DOMRectList::DOMRectList(const std::vector<gfx::QuadF>& quads) {
  for (const gfx::QuadF& quad : quads) {
    list_.push_back(DOMRect::FromRectF(quad.BoundingBox()));
  }
}

DOMRectList::~DOMRectList() = default;

// static
bindings::ScriptWrappable* DOMRectList::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMRectList>(
      info, bindings::V8DOMRectList::kWrapperTypeInfo);
}

const bindings::WrapperTypeInfo* DOMRectList::GetWrapperTypeInfo() const {
  return &bindings::V8DOMRectList::kWrapperTypeInfo;
}

void DOMRectList::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(list_);
  bindings::ScriptWrappable::Trace(visitor);
}

DOMRect* DOMRectList::Item(uint32_t index) const {
  if (index >= list_.size()) {
    return nullptr;
  }
  return list_[index];
}

}  // namespace mitto
