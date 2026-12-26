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
// Upstream: third_party/blink/renderer/core/css/font_face_set_load_event.cc

#include "mitto/dom/font_face_set_load_event.h"

#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_font_face_set_load_event.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/script_values.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// static
FontFaceSetLoadEvent* FontFaceSetLoadEvent::Create(
    const std::u16string& type,
    const bindings::FontFaceSetLoadEventInit& init) {
  return bindings::MakeGarbageCollected<FontFaceSetLoadEvent>(type, init);
}

// static
FontFaceSetLoadEvent* FontFaceSetLoadEvent::CreateForFontFaces(
    const std::u16string& type,
    const HeapVector<FontFace>& font_faces) {
  bindings::FontFaceSetLoadEventInit init;
  // `font_faces` holds them until the event does.
  for (size_t i = 0; i < font_faces.size(); ++i) {
    init.fontfaces.push_back(font_faces[i]);
  }
  FontFaceSetLoadEvent* const event = Create(type, init);
  event->SetTrusted(true);
  return event;
}

FontFaceSetLoadEvent::FontFaceSetLoadEvent(
    const std::u16string& type,
    const bindings::FontFaceSetLoadEventInit& init)
    : Event(type, init) {
  for (FontFace* const font_face : init.fontfaces) {
    font_faces_.push_back(font_face);
  }
}

FontFaceSetLoadEvent::~FontFaceSetLoadEvent() = default;

const bindings::WrapperTypeInfo* FontFaceSetLoadEvent::GetWrapperTypeInfo()
    const {
  return &bindings::V8FontFaceSetLoadEvent::kWrapperTypeInfo;
}

void FontFaceSetLoadEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  font_faces_.Trace(visitor);
}

v8::Local<v8::Value> FontFaceSetLoadEvent::Fontfaces() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  std::vector<v8::Local<v8::Value>> items;
  items.reserve(font_faces_.size());
  for (FontFace* const font_face : font_faces_.ToVector()) {
    items.push_back(font_face->ToV8(isolate));
  }
  return FrozenArray(isolate, items);
}

}  // namespace mitto
