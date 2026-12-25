// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright (C) 2016 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//  * Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
//  * Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/visual_viewport.h"

#include "mitto/bindings/v8_visual_viewport.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/scrollable_area.h"

namespace mitto {

// static
VisualViewport* VisualViewport::Create(Window* window) {
  return bindings::MakeGarbageCollected<VisualViewport>(window);
}

// static
bindings::ScriptWrappable* VisualViewport::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<VisualViewport>(
      info, bindings::V8VisualViewport::kWrapperTypeInfo, /*window=*/nullptr);
}

VisualViewport::VisualViewport(Window* window) : window_(window) {}

VisualViewport::~VisualViewport() = default;

const bindings::WrapperTypeInfo* VisualViewport::GetWrapperTypeInfo() const {
  return &bindings::V8VisualViewport::kWrapperTypeInfo;
}

void VisualViewport::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  EventTarget::Trace(visitor);
}

double VisualViewport::PageLeft() const {
  return window_ ? window_->ScrollX() : 0;
}

double VisualViewport::PageTop() const {
  return window_ ? window_->ScrollY() : 0;
}

double VisualViewport::Width() const {
  if (!window_ || !window_->GetFrame()) {
    return 0;
  }
  return AdjustForZoom(SizeAfterLayout().width());
}

double VisualViewport::Height() const {
  if (!window_ || !window_->GetFrame()) {
    return 0;
  }
  return AdjustForZoom(SizeAfterLayout().height());
}

double VisualViewport::Scale() const {
  return window_ && window_->GetFrame() ? 1 : 0;
}

void VisualViewport::ListenersChanged(std::u16string_view type) {
  if (type == u"resize" && window_ && window_->GetFrame()) {
    window_->Document()
        ->EnsureFrameScrolling()
        .VisualViewportListenersChanged();
  }
}

gfx::Size VisualViewport::SizeAfterLayout() const {
  Document& document = *window_->Document();
  document.UpdateStyleAndLayout();
  const LayoutView* const view = document.GetLayoutView();
  if (!view) {
    // A frame with no box, whose size is what it was.
    return ToRoundedSize(
        document.GetStyleEngine()->InitialContainingBlockSize());
  }
  return window_->GetFrame()->Parent() ? VisibleContentSize(*view)
                                       : ViewportClientSize(*view);
}

double VisualViewport::AdjustForZoom(int length) const {
  const float zoom = window_->Document()->GetStyleEngine()->InitialZoom();
  // Whole pixels in the frame of another document, as its layout viewport has
  // them, and otherwise VisualViewport::VisibleWidthCSSPx() and its kin.
  return window_->GetFrame()->Parent()
             ? AdjustForAbsoluteZoom::AdjustInt(length, zoom)
             : length / zoom;
}

}  // namespace mitto
