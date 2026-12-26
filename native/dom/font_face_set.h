// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// CSS Font Loading's FontFaceSet, document.fonts: the faces of the document's
// @font-face rules and those that scripts add. No face loads anything yet
// (roadmap, M9), so that the set has always loaded its fonts. load(), check(),
// ready and the events are Known Gaps, and so is the set of a worker, which is
// one without a document and stays empty.
//
// Upstream: third_party/blink/renderer/core/css/font_face_set.cc
// Upstream: third_party/blink/renderer/core/css/font_face_set.h
// Upstream: third_party/blink/renderer/core/css/font_face_set_document.cc

#ifndef MITTO_DOM_FONT_FACE_SET_H_
#define MITTO_DOM_FONT_FACE_SET_H_

#include <stddef.h>

#include <string>

#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class PairIterationSource;
}  // namespace bindings

class Document;
class FontFace;
class FontFaceCache;
class StyleEngine;

class FontFaceSet final : public EventTarget {
 public:
  // The one a Known Gap gives, whose wrapper is of `info`.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  // Null for `document` makes the set of a worker.
  explicit FontFaceSet(Document* document);
  ~FontFaceSet() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: its setlike's and status. A face of a rule
  // is in the set, but no script adds it or takes it out.
  size_t size() const;
  bool Has(FontFace* font_face) const;
  void AddForBinding(FontFace* font_face,
                     bindings::ExceptionState& exception_state);
  bool DeleteForBinding(FontFace* font_face);
  void ClearForBinding();
  bindings::PairIterationSource* CreateIterationSource();
  std::u16string Status() const { return u"loaded"; }

  // The faces of scripts, for a new StyleEngine of the document.
  void AddFontFacesTo(FontFaceCache& cache) const;

 private:
  class IterationSource;

  // The style engine of the document, or null if no window shows it.
  StyleEngine* ActiveStyleEngine() const;
  // CSSConnectedFontFaceList(): those of the rules as they are now.
  const HeapVector<FontFace>& CssConnectedFontFaces(StyleEngine& engine) const;

  const cppgc::Member<Document> document_;
  // Those of scripts, in the order they came.
  HeapVector<FontFace> font_faces_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FONT_FACE_SET_H_
