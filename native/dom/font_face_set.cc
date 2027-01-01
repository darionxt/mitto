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

#include <algorithm>
#include <optional>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_font_face_set.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/css_font_face.h"
#include "mitto/dom/css_segmented_font_face.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/font_face_cache.h"
#include "mitto/dom/font_face_set_load_event.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_resolver.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selector.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-isolate.h"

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

using LoadStatus = FontFace::LoadStatus;

// What load() and check() say of a text that names no font.
DOMException* UnresolvedFontError(const std::u16string& font) {
  return DOMException::Create(
      base::StrCat({u"Could not resolve '", font, u"' as a font."}),
      u"SyntaxError");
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
    visitor->Trace(font_faces_);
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

// Settles the promise of load(): with the faces, once each has loaded, or with
// the error of the first that failed.
class FontFaceSet::LoadFontPromiseResolver final
    : public cppgc::GarbageCollected<LoadFontPromiseResolver>,
      public FontFace::LoadFontCallback {
 public:
  LoadFontPromiseResolver(
      v8::Isolate* isolate,
      const HeapValueVector<cppgc::Member<FontFace>>& font_faces)
      : resolver_(
            bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(
                isolate)),
        loading_count_(font_faces.size()) {
    for (FontFace* const font_face : font_faces) {
      font_faces_.push_back(font_face);
    }
  }
  LoadFontPromiseResolver(const LoadFontPromiseResolver&) = delete;
  LoadFontPromiseResolver& operator=(const LoadFontPromiseResolver&) = delete;

  v8::Local<v8::Promise> Promise(v8::Isolate* isolate) const {
    return resolver_->Promise(isolate);
  }

  void LoadFonts() {
    if (loading_count_ == 0) {
      Resolve();
      return;
    }
    for (FontFace* const font_face : font_faces_.ToVector()) {
      font_face->LoadWithCallback(*this);
      font_face->DidBeginImperativeLoad();
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(resolver_);
    visitor->Trace(font_faces_);
  }

 private:
  void Resolve() {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    std::vector<v8::Local<v8::Value>> items;
    for (FontFace* const font_face : font_faces_.ToVector()) {
      items.push_back(font_face->ToV8(isolate));
    }
    resolver_->Resolve(isolate,
                       v8::Array::New(isolate, items.data(), items.size()));
  }

  // FontFace::LoadFontCallback:
  void NotifyLoaded(FontFace& font_face) override {
    if (--loading_count_ == 0) {
      // Nothing, if one failed.
      Resolve();
    }
  }
  void NotifyError(FontFace& font_face) override {
    --loading_count_;
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    resolver_->Reject(isolate, font_face.GetError()->ToV8(isolate));
  }

  const cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  HeapVector<FontFace> font_faces_;
  size_t loading_count_;
};

// static
bindings::ScriptWrappable* FontFaceSet::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<FontFaceSet>(
      info, bindings::V8FontFaceSet::kWrapperTypeInfo, /*document=*/nullptr);
}

// One that comes after DidLayout() would have told it that the document has
// loaded has nothing to wait for. A document without a window is never laid
// out.
FontFaceSet::FontFaceSet(Document* document)
    : document_(document),
      is_ready_pending_(!document || !document->DefaultView() ||
                        !document->LoadEventFinished()) {}

FontFaceSet::~FontFaceSet() = default;

const bindings::WrapperTypeInfo* FontFaceSet::GetWrapperTypeInfo() const {
  return &bindings::V8FontFaceSet::kWrapperTypeInfo;
}

void FontFaceSet::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(document_);
  visitor->Trace(font_faces_);
  visitor->Trace(loading_fonts_);
  visitor->Trace(loaded_fonts_);
  visitor->Trace(failed_fonts_);
  visitor->Trace(ready_);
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
  if (font_face->GetLoadStatus() == LoadStatus::kLoading) {
    AddToLoadingFonts(*font_face);
  }
  // A face of another window's told only the document of that.
  if (font_face->GetCssFontFace().MayLoad()) {
    document_->DidNameFontSource();
  }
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
  if (font_face->GetLoadStatus() == LoadStatus::kLoading) {
    RemoveFromLoadingFonts(*font_face);
  }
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
    if (font_faces_[i]->GetLoadStatus() == LoadStatus::kLoading) {
      RemoveFromLoadingFonts(*font_faces_[i]);
    }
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

v8::Local<v8::Promise> FontFaceSet::Load(const std::u16string& font,
                                         const std::u16string& text) {
  StyleEngine* const engine = ActiveStyleEngine();
  if (!engine) {
    return v8::Local<v8::Promise>();
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const std::optional<fonts::FontDescription> description =
      ResolveFont(font, *engine);
  if (!description) {
    return bindings::RejectedPromise(isolate,
                                     UnresolvedFontError(font)->ToV8(isolate));
  }
  HeapValueVector<cppgc::Member<FontFace>> font_faces;
  for (const fonts::FontFamily& family : description->families) {
    if (family.is_generic) {
      continue;
    }
    if (const CssSegmentedFontFace* const segmented_font_face =
            engine->GetFontFaceCache().Get(
                description->GetFontSelectionRequest(), family.name)) {
      segmented_font_face->Match(text, font_faces);
    }
  }
  auto* const resolver =
      bindings::MakeGarbageCollected<LoadFontPromiseResolver>(isolate,
                                                              font_faces);
  const v8::Local<v8::Promise> promise = resolver->Promise(isolate);
  resolver->LoadFonts();
  return promise;
}

bool FontFaceSet::Check(const std::u16string& font,
                        const std::u16string& text,
                        bindings::ExceptionState& exception_state) {
  StyleEngine* const engine = ActiveStyleEngine();
  if (!engine) {
    return false;
  }
  const std::optional<fonts::FontDescription> description =
      ResolveFont(font, *engine);
  if (!description) {
    exception_state.ThrowDOMException(
        UnresolvedFontError(font)->ToV8(v8::Isolate::GetCurrent()));
    return false;
  }
  // The faces of the families that the Machine does not have itself.
  CPPGC_PLUGIN_IGNORE("The engine's FontFaceCache holds them.")
  std::vector<const CssSegmentedFontFace*> groups;
  for (const fonts::FontFamily& family : description->families) {
    if (family.is_generic ||
        engine->GetFontCache().IsPlatformFamilyMatchAvailable(*description,
                                                              family)) {
      continue;
    }
    if (const CssSegmentedFontFace* const segmented_font_face =
            engine->GetFontFaceCache().Get(
                description->GetFontSelectionRequest(), family.name)) {
      groups.push_back(segmented_font_face);
    }
  }
  for (size_t i = 0; !groups.empty() && i < text.size();) {
    UChar32 character;
    U16_NEXT(text, i, text.size(), character);
    // CodePointAtOrZero(): 0 for a surrogate that is none of a pair.
    if (U_IS_SURROGATE(character)) {
      character = 0;
    }
    if (std::ranges::any_of(
            groups, [character](const CssSegmentedFontFace* faces) {
              return !faces->CheckFont(static_cast<uint32_t>(character));
            })) {
      return false;
    }
  }
  return true;
}

v8::Local<v8::Promise> FontFaceSet::Ready() {
  StyleEngine* const engine = ActiveStyleEngine();
  if (document_ && !engine) {
    return v8::Local<v8::Promise>();
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // The page's changes may need other fonts, whose load makes a new promise.
  if (engine && !is_ready_pending_) {
    UpdateLayoutForLoads(*engine);
  }
  if (ready_) {
    return ready_->Promise(isolate);
  }
  auto* const ready =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  if (!is_ready_pending_) {
    // Reads the set's `then`, a script's, which may load a font. As in Blink,
    // `ready` stays this promise even so.
    ready->Resolve(isolate, ToV8(isolate));
  }
  if (!ready_) {
    ready_ = ready;
  }
  return ready->Promise(isolate);
}

void FontFaceSet::AddFontFacesTo(FontFaceCache& cache) const {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    cache.AddFontFace(*font_faces_[i], /*css_connected=*/false);
  }
}

StyleEngine* FontFaceSet::ActiveStyleEngine() const {
  Window* const window =
      document_ ? document_->ExecutionContextWindow() : nullptr;
  if (!window || !window->HasContext() || !window->HasDocument()) {
    return nullptr;
  }
  return &window->GetDocument().EnsureStyleEngine(window->Start(),
                                                  MediaValuesFor(*window));
}

const HeapVector<FontFace>& FontFaceSet::CssConnectedFontFaces(
    StyleEngine& engine) const {
  // StyleEngine::UpdateActiveStyle().
  engine.UpdateVersion();
  return engine.GetFontFaceCache().CssConnectedFontFaces();
}

std::optional<fonts::FontDescription> FontFaceSet::ResolveFont(
    const std::u16string& font,
    StyleEngine& engine) const {
  const std::vector<CssPropertyValue> properties = CssPropertyParser::ParseFont(
      font, *engine.GetDocument().MakeCssParserContext(
                CssParserMode::kHtmlStandardMode));
  if (properties.empty()) {
    return std::nullopt;
  }
  return ComputeFont(properties, engine);
}

void FontFaceSet::UpdateLayoutForLoads(StyleEngine& engine) {
  engine.UpdateVersion();
  Document& document = engine.GetDocument();
  if (document.NeedsLayoutForFonts() && !document.IsInFrameWithoutBox()) {
    document.UpdateStyleAndLayout();
  }
}

void FontFaceSet::BeginFontLoading(FontFace& font_face) {
  AddToLoadingFonts(font_face);
}

void FontFaceSet::DidLayout() {
  if (ShouldSignalReady()) {
    HandlePendingEventsAndPromisesSoon();
  }
}

bool FontFaceSet::HasLoadingFaceOfAnotherWindow() const {
  for (size_t i = 0; i < font_faces_.size(); ++i) {
    const FontFace& font_face = *font_faces_[i];
    if (font_face.GetLoadStatus() == LoadStatus::kLoading &&
        font_face.GetDocument() != document_) {
      return true;
    }
  }
  return false;
}

void FontFaceSet::NotifyLoaded(FontFace& font_face) {
  loaded_fonts_.push_back(&font_face);
  RemoveFromLoadingFonts(font_face);
}

void FontFaceSet::NotifyError(FontFace& font_face) {
  failed_fonts_.push_back(&font_face);
  RemoveFromLoadingFonts(font_face);
}

void FontFaceSet::AddToLoadingFonts(FontFace& font_face) {
  if (!is_loading_) {
    is_loading_ = true;
    should_fire_loading_event_ = true;
    if (!is_ready_pending_) {
      is_ready_pending_ = true;
      ready_ = nullptr;
    }
    HandlePendingEventsAndPromisesSoon();
  }
  if (!IndexOf(loading_fonts_, font_face)) {
    loading_fonts_.push_back(&font_face);
  }
  font_face.AddCallback(*this);
}

void FontFaceSet::RemoveFromLoadingFonts(FontFace& font_face) {
  if (const std::optional<size_t> index = IndexOf(loading_fonts_, font_face)) {
    loading_fonts_.erase(*index);
  }
  if (loading_fonts_.empty()) {
    HandlePendingEventsAndPromisesSoon();
  }
}

void FontFaceSet::HandlePendingEventsAndPromisesSoon() {
  Window* const window =
      document_ ? document_->ExecutionContextWindow() : nullptr;
  if (pending_task_queued_ || !window) {
    return;
  }
  pending_task_queued_ = true;
  PostWindowTask(window, TaskType::kFontLoading,
                 base::BindOnce(&FontFaceSet::HandlePendingEventsAndPromises,
                                cppgc::Persistent<FontFaceSet>(this)));
}

void FontFaceSet::HandlePendingEventsAndPromises() {
  pending_task_queued_ = false;
  FireLoadingEvent();
  FireDoneEventIfPossible();
}

void FontFaceSet::FireLoadingEvent() {
  if (should_fire_loading_event_) {
    should_fire_loading_event_ = false;
    DispatchEvent(FontFaceSetLoadEvent::CreateForFontFaces(u"loading"));
  }
}

void FontFaceSet::FireDoneEventIfPossible() {
  StyleEngine* const engine = ActiveStyleEngine();
  if (!engine || !ShouldSignalReady()) {
    return;
  }
  // What changed since may need other fonts, which begin to load here.
  UpdateLayoutForLoads(*engine);
  if (!should_fire_loading_event_ && ShouldSignalReady()) {
    FireDoneEvent();
  }
}

void FontFaceSet::FireDoneEvent() {
  if (is_loading_) {
    FontFaceSetLoadEvent* const done_event =
        FontFaceSetLoadEvent::CreateForFontFaces(u"loadingdone", loaded_fonts_);
    loaded_fonts_.clear();
    FontFaceSetLoadEvent* error_event = nullptr;
    if (!failed_fonts_.empty()) {
      error_event = FontFaceSetLoadEvent::CreateForFontFaces(u"loadingerror",
                                                             failed_fonts_);
      failed_fonts_.clear();
    }
    is_loading_ = false;
    DispatchEvent(done_event);
    if (error_event) {
      DispatchEvent(error_event);
    }
  }

  // As in Blink, `ready` does not wait for a load that a listener of these
  // events began.
  if (is_ready_pending_) {
    is_ready_pending_ = false;
    if (ready_) {
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      ready_->Resolve(isolate, ToV8(isolate));
    }
  }
}

bool FontFaceSet::ShouldSignalReady() const {
  return loading_fonts_.empty() && (is_loading_ || is_ready_pending_);
}

}  // namespace mitto
