// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2009 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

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
