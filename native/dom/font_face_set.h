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
// @font-face rules and those that scripts add. It says which of them load, by
// its status, its events and the promise of `ready`, and loads those that a
// font asks for. The set of a worker is a Known Gap: one without a document,
// which stays empty.
//
// Upstream: third_party/blink/renderer/core/css/font_face_set.cc
// Upstream: third_party/blink/renderer/core/css/font_face_set.h
// Upstream: third_party/blink/renderer/core/css/font_face_set_document.cc

#ifndef MITTO_DOM_FONT_FACE_SET_H_
#define MITTO_DOM_FONT_FACE_SET_H_

#include <stddef.h>

#include <optional>
#include <string>

#include "mitto/dom/event_target.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class PairIterationSource;
class ScriptPromiseResolver;
}  // namespace bindings

namespace fonts {
struct FontDescription;
}  // namespace fonts

class Document;
class FontFaceCache;
class StyleEngine;

class FontFaceSet final : public EventTarget,
                          public FontFace::LoadFontCallback {
 public:
  // The one a Known Gap gives, whose wrapper is of `info`.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  // Null for `document` makes the set of a worker.
  explicit FontFaceSet(Document* document);
  ~FontFaceSet() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. A face of a rule is in the set, but no script
  // adds it or takes it out.
  size_t size() const;
  bool Has(FontFace* font_face) const;
  void AddForBinding(FontFace* font_face,
                     bindings::ExceptionState& exception_state);
  bool DeleteForBinding(FontFace* font_face);
  void ClearForBinding();
  bindings::PairIterationSource* CreateIterationSource();
  v8::Local<v8::Promise> Load(const std::u16string& font,
                              const std::u16string& text);
  bool Check(const std::u16string& font,
             const std::u16string& text,
             bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> Ready();
  std::u16string Status() const { return is_loading_ ? u"loading" : u"loaded"; }

  // The faces of scripts, for a new StyleEngine of the document.
  void AddFontFacesTo(FontFaceCache& cache) const;

  // A face of the set begins to load.
  void BeginFontLoading(FontFace& font_face);
  // The document, whose load event has finished, has its boxes up to date.
  void DidLayout();
  // Whether a face of a script in another window loads just now. The end of its
  // load reaches the document of that window alone, so text that is laid out
  // here before then keeps the next font of its style, as in Blink.
  bool HasLoadingFaceOfAnotherWindow() const;

  // FontFace::LoadFontCallback:
  void NotifyLoaded(FontFace& font_face) override;
  void NotifyError(FontFace& font_face) override;

 private:
  class IterationSource;
  class LoadFontPromiseResolver;

  // GetDocument() and InActiveContext(): the style engine of the document that
  // the set's window shows, or null once that window is gone. For a document
  // that a script made, that is the script's own, and not the one of the set.
  StyleEngine* ActiveStyleEngine() const;
  // CSSConnectedFontFaceList(): those of the rules as they are now.
  const HeapVector<FontFace>& CssConnectedFontFaces(StyleEngine& engine) const;

  // ResolveFontStyle(): what `font`, a value of the font shorthand, asks for,
  // or nullopt for any other text.
  std::optional<fonts::FontDescription> ResolveFont(const std::u16string& font,
                                                    StyleEngine& engine) const;
  // Document::UpdateStyleAndLayout(), for the loads that it begins. Without a
  // face that may load there are none, and nothing is laid out.
  void UpdateLayoutForLoads(StyleEngine& engine);

  void AddToLoadingFonts(FontFace& font_face);
  void RemoveFromLoadingFonts(FontFace& font_face);
  void HandlePendingEventsAndPromisesSoon();
  void HandlePendingEventsAndPromises();
  void FireLoadingEvent();
  void FireDoneEventIfPossible();
  void FireDoneEvent();
  bool ShouldSignalReady() const;

  const cppgc::Member<Document> document_;
  // Those of scripts, in the order they came.
  HeapVector<FontFace> font_faces_;

  bool is_loading_ = false;
  bool should_fire_loading_event_ = false;
  bool pending_task_queued_ = false;
  // Each at most once.
  HeapVector<FontFace> loading_fonts_;
  // Since the last `loadingdone`.
  HeapVector<FontFace> loaded_fonts_;
  HeapVector<FontFace> failed_fonts_;
  // Whether the promise of `ready` is pending, which is so though no script has
  // asked for it, and null until one does.
  bool is_ready_pending_ = true;
  cppgc::Member<bindings::ScriptPromiseResolver> ready_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FONT_FACE_SET_H_
