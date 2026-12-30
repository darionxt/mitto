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
//
// The video element, which loads its poster. Playing media stays out of the
// Runtime, so its film never has a frame to show, and its members beyond its
// attributes are Known Gaps.
//
// Upstream: third_party/blink/renderer/core/html/media/html_video_element.h
// Upstream: third_party/blink/renderer/core/html/media/html_video_element.cc
// Upstream: third_party/blink/renderer/core/html/media/html_media_element.cc
// Upstream: third_party/blink/renderer/core/loader/lazy_media_helper.cc

#ifndef MITTO_DOM_HTML_VIDEO_ELEMENT_H_
#define MITTO_DOM_HTML_VIDEO_ELEMENT_H_

#include <optional>
#include <string>

#include "mitto/dom/html_media_element.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ImageLoader;

class HTMLVideoElement final : public HTMLMediaElement {
 public:
  static HTMLVideoElement* Create(Document& document);

  explicit HTMLVideoElement(Document& document);

  void Trace(cppgc::Visitor* visitor) const override;
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The poster attribute, unless it has only spaces.
  std::optional<std::u16string> ImageSourceURL() const;
  // The poster's URL, empty for none.
  GURL PosterImageURL() const;

  // HTMLMediaElement::SourceWasAdded(): a `source` has come into it, or with
  // it into the document.
  void SourceWasAdded();
  // The poster's, or null without one.
  const ImageLoader* GetImageLoader() const { return image_loader_.Get(); }
  // One that waits has come near the viewport, or is lazy no longer.
  void LoadDeferredMediaIfNeeded();

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void DidCloneAttributes() override;
  void DidAttachBoxes() override;

 private:
  // HTMLMediaElement's, of a loading attribute of `lazy`.
  enum class LazyMediaLoadState {
    kNone,
    // Waits until the element comes near the viewport.
    kDeferred,
    // It came near, or is lazy no longer.
    kFullMedia,
  };

  // The element's part of AttributeChanged(), which a clone's attributes go
  // through too.
  void VideoAttributeChanged(const QualifiedName& name,
                             const std::u16string* old_value,
                             const std::u16string* new_value);

  void UpdatePosterImage();
  // From a microtask, by which all attributes are there.
  void UpdatePosterImageInternal();
  void UpdateImageLoader();

  // Whether it loads lazily, which a Page can do without.
  bool HasLazyLoadingAttribute() const;
  // LazyMediaHelper::ShouldDeferMediaLoad(): whether a film waits, which none
  // does where no script runs. A poster alone waits there too.
  bool ShouldDeferMediaLoad() const;
  // Whether it has a src or a source to choose a film from.
  bool HasMediaSources() const;
  // What HTMLMediaElement::SelectMediaResource() does for a lazy element.
  void DeferMediaIfLazy();
  void OnLazyLoadResumed();
  // Has the next frame give a lazy element without a poster its box, as each of
  // Blink's frames does.
  void RequestBoxIfLazy();

  // Runs the member `method` as a microtask of the document's agent, while the
  // element lives.
  void EnqueueMicrotaskOf(void (HTMLVideoElement::*method)());

  cppgc::Member<ImageLoader> image_loader_;
  LazyMediaLoadState lazy_media_load_state_ = LazyMediaLoadState::kNone;
  bool poster_deferred_for_lazy_load_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_VIDEO_ELEMENT_H_
