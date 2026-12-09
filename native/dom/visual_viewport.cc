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

namespace mitto {

// static
VisualViewport* VisualViewport::Create(const PageStart& start) {
  return bindings::MakeGarbageCollected<VisualViewport>(start);
}

// static
bindings::ScriptWrappable* VisualViewport::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  PageStart start;
  start.viewport_width = 0;
  start.viewport_height = 0;
  return bindings::MakeForKnownGap<VisualViewport>(
      info, bindings::V8VisualViewport::kWrapperTypeInfo, start);
}

// The viewport less its scrollbars, which a page that does not overflow it
// has none of.
VisualViewport::VisualViewport(const PageStart& start)
    : width_(start.viewport_width), height_(start.viewport_height) {}

VisualViewport::~VisualViewport() = default;

const bindings::WrapperTypeInfo* VisualViewport::GetWrapperTypeInfo() const {
  return &bindings::V8VisualViewport::kWrapperTypeInfo;
}

}  // namespace mitto
