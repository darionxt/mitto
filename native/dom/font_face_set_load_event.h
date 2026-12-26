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
// CSS Font Loading's FontFaceSetLoadEvent, with which a FontFaceSet says that
// its faces load, and which of them have loaded or failed.
//
// Upstream: third_party/blink/renderer/core/css/font_face_set_load_event.h
// Upstream: third_party/blink/renderer/core/css/font_face_set_load_event.cc

#ifndef MITTO_DOM_FONT_FACE_SET_LOAD_EVENT_H_
#define MITTO_DOM_FONT_FACE_SET_LOAD_EVENT_H_

#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class FontFace;

class FontFaceSetLoadEvent final : public Event {
 public:
  // A page's own event.
  static FontFaceSetLoadEvent* Create(
      const std::u16string& type,
      const bindings::FontFaceSetLoadEventInit& init);
  // CreateForFontFaces(): a trusted one of a set's.
  static FontFaceSetLoadEvent* CreateForFontFaces(
      const std::u16string& type,
      const std::vector<FontFace*>& font_faces = {});

  FontFaceSetLoadEvent(const std::u16string& type,
                       const bindings::FontFaceSetLoadEventInit& init);
  ~FontFaceSetLoadEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface. Each read gives another array, as in Blink,
  // though the interface says [SameObject].
  v8::Local<v8::Value> Fontfaces() const;

 private:
  HeapVector<FontFace> font_faces_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FONT_FACE_SET_LOAD_EVENT_H_
