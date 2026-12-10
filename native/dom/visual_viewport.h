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
//
// CSSOM View's VisualViewport, the window's visualViewport: the viewport of a
// page that is neither zoomed nor scrolled, as large as the Machine's
// viewport, since a Page lays nothing out that would overflow it (roadmap,
// M9). No resize or scroll event comes.
//
// Upstream: third_party/blink/renderer/core/frame/dom_visual_viewport.cc

#ifndef MITTO_DOM_VISUAL_VIEWPORT_H_
#define MITTO_DOM_VISUAL_VIEWPORT_H_

#include "mitto/dom/event_target.h"
#include "mitto/page_messages.h"

namespace mitto {

class VisualViewport final : public EventTarget {
 public:
  static VisualViewport* Create(const PageStart& start);
  // One of a viewport of no size, for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  explicit VisualViewport(const PageStart& start);
  ~VisualViewport() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  double OffsetLeft() const { return 0; }
  double OffsetTop() const { return 0; }
  double PageLeft() const { return 0; }
  double PageTop() const { return 0; }
  double Width() const { return width_; }
  double Height() const { return height_; }
  double Scale() const { return 1; }

 private:
  const double width_;
  const double height_;
};

}  // namespace mitto

#endif  // MITTO_DOM_VISUAL_VIEWPORT_H_
