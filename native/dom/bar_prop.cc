// Copyright (C) 2007, 2010 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/bar_prop.h"

#include "mitto/bindings/v8_bar_prop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
BarProp* BarProp::Create(Window& window) {
  return bindings::MakeGarbageCollected<BarProp>(&window);
}

// static
bindings::ScriptWrappable* BarProp::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<BarProp>(
      info, bindings::V8BarProp::kWrapperTypeInfo, nullptr);
}

BarProp::BarProp(Window* window) : window_(window) {}
BarProp::~BarProp() = default;

const bindings::WrapperTypeInfo* BarProp::GetWrapperTypeInfo() const {
  return &bindings::V8BarProp::kWrapperTypeInfo;
}

void BarProp::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
}

bool BarProp::Visible() const {
  const Window* const window = window_.Get();
  if (!window || !window->HasContext()) {
    return false;
  }
  // Each bar of a popup's window is hidden, and each of a tab's shown.
  mitto::Frame* const frame = window->GetFrame();
  return !frame || !frame->IsPopup();
}

}  // namespace mitto
