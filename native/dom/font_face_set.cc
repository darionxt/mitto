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

#include "mitto/dom/font_face_set.h"

#include <optional>

#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_font_face_set.h"
#include "mitto/dom/document.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/font_face_cache.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/fonts/font_selector.h"

namespace mitto {

namespace {

std::optional<size_t> IndexOf(const HeapVector<FontFace>& font_faces,
                              const FontFace& font_face) {
  for (size_t i = 0; i < font_faces.size(); ++i) {
    if (font_faces[i] == &font_face) {
      return i;
    }
  }
  return std::nullopt;
}

}  // namespace

// Goes through the faces that were in the set when it was made: Blink cannot
// tell it of changes of the rules.
class FontFaceSet::IterationSource final
    : public bindings::PairIterationSource {
 public:
  IterationSource() = default;

  void Add(const HeapVector<FontFace>& font_faces) {
    for (size_t i = 0; i < font_faces.size(); ++i) {
      font_faces_.push_back(font_faces[i]);
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    font_faces_.Trace(visitor);
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    if (index_ == font_faces_.size()) {
      return false;
    }
    // A setlike's item is its own key.
    const v8::Local<v8::Value> item =
        bindings::ToV8(isolate, font_faces_[index_++]);
    *key = item;
    *value = item;
    return true;
  }

 private:
  HeapVector<FontFace> font_faces_;
  size_t index_ = 0;
};

// static
bindings::ScriptWrappable* FontFaceSet::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<FontFaceSet>(
      info, bindings::V8FontFaceSet::kWrapperTypeInfo, /*document=*/nullptr);
}

FontFaceSet::FontFaceSet(Document* document) : document_(document) {}

FontFaceSet::~FontFaceSet() = default;

const bindings::WrapperTypeInfo* FontFaceSet::GetWrapperTypeInfo() const {
  return &bindings::V8FontFaceSet::kWrapperTypeInfo;
}

void FontFaceSet::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(document_);
  font_faces_.Trace(visitor);
}

size_t FontFaceSet::size() const {
  StyleEngine* const engine = ActiveStyleEngine();
  return font_faces_.size() +
         (engine ? CssConnectedFontFaces(*engine).size() : 0);
}

bool FontFaceSet::Has(FontFace* font_face) const {
  StyleEngine* const engine = ActiveStyleEngine();
  return engine && (IndexOf(font_faces_, *font_face) ||
                    IndexOf(CssConnectedFontFaces(*engine), *font_face));
}

void FontFaceSet::AddForBinding(FontFace* font_face,
                                bindings::ExceptionState& exception_state) {
  StyleEngine* const engine = ActiveStyleEngine();
  if (!engine || IndexOf(font_faces_, *font_face) ||
      IndexOf(CssConnectedFontFaces(*engine), *font_face)) {
    return;
  }
  font_faces_.push_back(font_face);
  engine->GetFontFaceCache().AddFontFace(*font_face, /*css_connected=*/false);
  engine->FontsNeedUpdate(fonts::FontInvalidationReason::kGeneralInvalidation);
}

bool FontFaceSet::DeleteForBinding(FontFace* font_face) {
  StyleEngine* const engine = ActiveStyleEngine();
  const std::optional<size_t> index =
      engine ? IndexOf(font_faces_, *font_face) : std::nullopt;
  if (!index) {
    return false;
  }
  font_faces_.erase(*index);
  engine->GetFontFaceCache().RemoveFontFace(*font_face,
                                            /*css_connected=*/false);
  engine->FontsNeedUpdate(fonts::FontInvalidationReason::kFontFaceDeleted);
  return true;
}

void FontFaceSet::ClearForBinding() {
  StyleEngine* const engine = ActiveStyleEngine();
  if (!engine || font_faces_.empty()) {
    return;
  }
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    engine->GetFontFaceCache().RemoveFontFace(*font_faces_[i],
                                              /*css_connected=*/false);
  }
  font_faces_.clear();
  engine->FontsNeedUpdate(fonts::FontInvalidationReason::kGeneralInvalidation);
}

bindings::PairIterationSource* FontFaceSet::CreateIterationSource() {
  auto* const source = bindings::MakeGarbageCollected<IterationSource>();
  if (StyleEngine* const engine = ActiveStyleEngine()) {
    source->Add(CssConnectedFontFaces(*engine));
    source->Add(font_faces_);
  }
  return source;
}

void FontFaceSet::AddFontFacesTo(FontFaceCache& cache) const {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    cache.AddFontFace(*font_faces_[i], /*css_connected=*/false);
  }
}

StyleEngine* FontFaceSet::ActiveStyleEngine() const {
  if (!document_ || !document_->IsCurrentDocumentOfItsWindow()) {
    return nullptr;
  }
  Window& window = *document_->ExecutionContextWindow();
  return &document_->EnsureStyleEngine(window.Start(), MediaValuesFor(window));
}

const HeapVector<FontFace>& FontFaceSet::CssConnectedFontFaces(
    StyleEngine& engine) const {
  // StyleEngine::UpdateActiveStyle().
  engine.UpdateVersion();
  return engine.GetFontFaceCache().CssConnectedFontFaces();
}

}  // namespace mitto
