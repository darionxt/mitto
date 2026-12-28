// Copyright (C) 2007, 2010, 2011, 2012, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2007, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All rights
// reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/html_video_element.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_video_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/image_loader.h"
#include "mitto/dom/lazy_load_media_observer.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/window.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_media.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// GetLoadingAttributeValue(): any value but `lazy` is eager.
bool IsLazy(const std::u16string* loading) {
  return loading && base::EqualsCaseInsensitiveASCII(*loading, u"lazy");
}

// Whether the Page has LazyLoadVideoAndAudio, or on an isolate without the
// bindings' data, such as the boxes' tests make, stable's setting.
bool HasLazyLoadVideoAndAudio() {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return !features ||
         features->IsEnabled(bindings::RuntimeFeature::kLazyLoadVideoAndAudio);
}

}  // namespace

// static
HTMLVideoElement* HTMLVideoElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLVideoElement>(document);
}

HTMLVideoElement::HTMLVideoElement(Document& document)
    : HTMLMediaElement(document, u"video") {}

void HTMLVideoElement::Trace(cppgc::Visitor* visitor) const {
  HTMLMediaElement::Trace(visitor);
  visitor->Trace(image_loader_);
}

const bindings::WrapperTypeInfo* HTMLVideoElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLVideoElement::kWrapperTypeInfo;
}

std::optional<std::u16string> HTMLVideoElement::ImageSourceURL() const {
  const std::u16string* const poster = FindAttribute(u"poster");
  if (!poster || StripHTMLSpaces(*poster).empty()) {
    return std::nullopt;
  }
  return *poster;
}

GURL HTMLVideoElement::PosterImageURL() const {
  const std::optional<std::u16string> url = ImageSourceURL();
  return url ? GetDocument().CompleteUrl(StripHTMLSpaces(*url)) : GURL();
}

void HTMLVideoElement::SourceWasAdded() {
  // Without a src, the first one has the element choose a film, which it does
  // later.
  if (!FindAttribute(u"src") &&
      lazy_media_load_state_ == LazyMediaLoadState::kNone) {
    EnqueueMicrotaskOf(&HTMLVideoElement::DeferMediaIfLazy);
  }
}

Node::InsertionNotificationRequest HTMLVideoElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLMediaElement::InsertedInto(insertion_point);
  if (IsConnected() &&
      lazy_media_load_state_ == LazyMediaLoadState::kDeferred) {
    LazyLoadMediaObserver::StartMonitoring(*this);
  } else if (poster_deferred_for_lazy_load_ &&
             lazy_media_load_state_ == LazyMediaLoadState::kNone &&
             GetDocument().DefaultView() &&
             (!HasMediaSources() || ShouldDeferMediaLoad())) {
    // A poster alone, set before the element was inserted. One beside a film
    // waits here too, for which the film's selection defers it in Blink.
    lazy_media_load_state_ = LazyMediaLoadState::kDeferred;
    LazyLoadMediaObserver::StartMonitoring(*this);
  }
  RequestBoxIfLazy();
  if (image_loader_) {
    image_loader_->DidInsertElement();
  }
  return request;
}

void HTMLVideoElement::RemovedFrom(Node& insertion_point) {
  if (lazy_media_load_state_ == LazyMediaLoadState::kDeferred) {
    LazyLoadMediaObserver::StopMonitoring(*this);
  }
  HTMLMediaElement::RemovedFrom(insertion_point);
}

void HTMLVideoElement::DidMoveToNewDocument(Document& old_document) {
  if (image_loader_) {
    image_loader_->ElementDidMoveToNewDocument();
  }
  HTMLMediaElement::DidMoveToNewDocument(old_document);
  if (image_loader_ || FindAttribute(u"poster")) {
    UpdatePosterImage();
  }
}

void HTMLVideoElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  HTMLMediaElement::AttributeChanged(name, old_value, new_value);
  VideoAttributeChanged(name, old_value, new_value);
}

void HTMLVideoElement::DidCloneAttributes() {
  HTMLMediaElement::DidCloneAttributes();
  const std::vector<Attribute> attributes = this->attributes();
  for (const Attribute& attribute : attributes) {
    VideoAttributeChanged(attribute.name, nullptr, &attribute.value);
  }
}

void HTMLVideoElement::DidAttachBoxes() {
  // An image of its style may take the place of the video.
  if (auto* const box = DynamicTo<LayoutVideo>(GetLayoutObject())) {
    box->UpdateNaturalSize();
  }
  if (image_loader_) {
    image_loader_->OnAttachLayoutTree();
  }
}

void HTMLVideoElement::VideoAttributeChanged(const QualifiedName& name,
                                             const std::u16string* old_value,
                                             const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"poster") {
    // Only a URL makes the loader, which then hears of each change. One that
    // doesn't parse is a URL that fails.
    if (image_loader_ || ImageSourceURL()) {
      UpdatePosterImage();
    }
  } else if (name.local_name == u"loading") {
    if (IsLazy(old_value) && !IsLazy(new_value)) {
      LoadDeferredMediaIfNeeded();
    }
    RequestBoxIfLazy();
  } else if (name.local_name == u"src" && new_value) {
    // InvokeLoadAlgorithm(), which selects the film later.
    lazy_media_load_state_ = LazyMediaLoadState::kNone;
    LazyLoadMediaObserver::StopMonitoring(*this);
    EnqueueMicrotaskOf(&HTMLVideoElement::DeferMediaIfLazy);
  }
}

void HTMLVideoElement::UpdatePosterImage() {
  if (!HasLazyLoadVideoAndAudio()) {
    UpdateImageLoader();
    return;
  }
  if (poster_deferred_for_lazy_load_) {
    return;
  }

  if (lazy_media_load_state_ == LazyMediaLoadState::kDeferred ||
      HasLazyLoadingAttribute()) {
    // As in Blink, a poster set on an element that is in the document and lazy
    // by then waits until something else starts the monitoring.
    poster_deferred_for_lazy_load_ = true;
    return;
  }

  // Defer to microtask to ensure all attributes are parsed.
  if (!image_loader_) {
    EnqueueMicrotaskOf(&HTMLVideoElement::UpdatePosterImageInternal);
    return;
  }
  image_loader_->UpdateFromElement();
}

void HTMLVideoElement::UpdatePosterImageInternal() {
  if (poster_deferred_for_lazy_load_ ||
      lazy_media_load_state_ == LazyMediaLoadState::kDeferred ||
      HasLazyLoadingAttribute()) {
    poster_deferred_for_lazy_load_ = true;
    if (!HasMediaSources() && GetDocument().DefaultView()) {
      lazy_media_load_state_ = LazyMediaLoadState::kDeferred;
      LazyLoadMediaObserver::StartMonitoring(*this);
    } else {
      DeferMediaIfLazy();
    }
    return;
  }
  UpdateImageLoader();
}

void HTMLVideoElement::UpdateImageLoader() {
  if (!image_loader_) {
    image_loader_ = bindings::MakeGarbageCollected<ImageLoader>(*this);
  }
  image_loader_->UpdateFromElement();
}

bool HTMLVideoElement::HasLazyLoadingAttribute() const {
  return HasLazyLoadVideoAndAudio() && IsLazy(FindAttribute(u"loading"));
}

bool HTMLVideoElement::ShouldDeferMediaLoad() const {
  Window* const window = GetDocument().DefaultView();
  return HasLazyLoadingAttribute() && window &&
         window->CanExecuteScripts(/*about_to_execute=*/false);
}

bool HTMLVideoElement::HasMediaSources() const {
  if (FindAttribute(u"src")) {
    return true;
  }
  for (const Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<const Element*>(child)->HasHTMLTagName(u"source")) {
      return true;
    }
  }
  return false;
}

void HTMLVideoElement::DeferMediaIfLazy() {
  if (lazy_media_load_state_ == LazyMediaLoadState::kFullMedia ||
      !HasMediaSources() || !ShouldDeferMediaLoad()) {
    return;
  }
  lazy_media_load_state_ = LazyMediaLoadState::kDeferred;
  // One out of the document waits until it is inserted.
  if (IsConnected()) {
    LazyLoadMediaObserver::StartMonitoring(*this);
  }
}

void HTMLVideoElement::LoadDeferredMediaIfNeeded() {
  if (lazy_media_load_state_ != LazyMediaLoadState::kDeferred) {
    return;
  }
  lazy_media_load_state_ = LazyMediaLoadState::kFullMedia;
  LazyLoadMediaObserver::StopMonitoring(*this);
  EnqueueMicrotaskOf(&HTMLVideoElement::OnLazyLoadResumed);
}

void HTMLVideoElement::OnLazyLoadResumed() {
  // The element may have another film by now.
  if (lazy_media_load_state_ != LazyMediaLoadState::kFullMedia) {
    return;
  }
  if (std::exchange(poster_deferred_for_lazy_load_, false)) {
    UpdateImageLoader();
  }
}

void HTMLVideoElement::RequestBoxIfLazy() {
  if (IsConnected() && HasLazyLoadingAttribute() && !FindAttribute(u"poster")) {
    GetDocument().RequestLayoutInFrame(LayoutReason::kLazyVideos);
  }
}

void HTMLVideoElement::EnqueueMicrotaskOf(void (HTMLVideoElement::*method)()) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  Window* const window = GetDocument().ContextWindow();
  if (!window || !window->HasContext() ||
      !ExecutionContext::V8ContextOf(isolate, window).ToLocal(&context)) {
    context = isolate->GetCurrentContext();
  }
  if (context.IsEmpty()) {
    // Nothing runs scripts for the document, so it loads nothing either.
    return;
  }
  const v8::Context::Scope context_scope(context);
  EnqueueMicrotask(
      isolate, base::BindOnce(
                   [](const cppgc::WeakPersistent<HTMLVideoElement>& element,
                      void (HTMLVideoElement::*method)()) {
                     if (element) {
                       (element.Get()->*method)();
                     }
                   },
                   cppgc::WeakPersistent<HTMLVideoElement>(this), method));
}

}  // namespace mitto
