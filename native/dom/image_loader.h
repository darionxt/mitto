// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2005, 2005 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The loader of an img's, an SVG image's, an image input's, or an object's or
// an embed's image, as Blink's ImageLoader runs the HTML Standard's "update
// the image data": the URL it chose, a microtask before the fetch unless the
// image is in the list of available images or the element is an object or an
// embed, the document's load event held back meanwhile, load or error from a
// task once the fetch ends, complete, and decode()'s promises. An SVG image
// fires its events as Blink's SVGImageLoader does, and an image input tells
// its type of the image's end as Blink's HTMLImageLoader does, which also
// fires error at an object for a status of 400 or more, and has it show its
// fallback content then, or load what came as its type.
//
// Upstream: third_party/blink/renderer/core/loader/image_loader.h
// Upstream: third_party/blink/renderer/core/loader/image_loader.cc
// Upstream: third_party/blink/renderer/core/svg/svg_image_loader.cc
// Upstream: third_party/blink/renderer/core/html/html_image_loader.cc
// Upstream: third_party/blink/renderer/core/loader/lazy_image_helper.cc

#ifndef MITTO_DOM_IMAGE_LOADER_H_
#define MITTO_DOM_IMAGE_LOADER_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>

#include "base/time/time.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/style_version.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;
class Element;
class HTMLImageElement;
class HTMLInputElement;
class HTMLPlugInElement;
class HTMLVideoElement;
class LayoutImageResource;
class SVGImageElement;
class Window;

class ImageLoader final : public cppgc::GarbageCollected<ImageLoader>,
                          public ResourceClient {
 public:
  enum UpdateFromElementBehavior {
    // The default.
    kUpdateNormal,
    // Loads again a URL that failed before, as a change of src does.
    kUpdateIgnorePreviousError,
    // A change of the viewport, which fires no error.
    kUpdateSizeChanged,
    // Bypasses the cache.
    kUpdateForcedReload,
    // From the microtask itself.
    kUpdateFromMicrotask,
  };

  explicit ImageLoader(HTMLImageElement& element);
  explicit ImageLoader(SVGImageElement& element);
  explicit ImageLoader(HTMLInputElement& element);
  // An object's or an embed's.
  explicit ImageLoader(HTMLPlugInElement& element);
  // A video's, of its poster, which fires no events.
  explicit ImageLoader(HTMLVideoElement& element);
  ImageLoader(const ImageLoader&) = delete;
  ImageLoader& operator=(const ImageLoader&) = delete;
  ~ImageLoader();

  void Trace(cppgc::Visitor* visitor) const override;

  void UpdateFromElement(UpdateFromElementBehavior behavior = kUpdateNormal);
  // The element has got a box, which takes the image if it shows none yet.
  void OnAttachLayoutTree();
  void ElementDidMoveToNewDocument();
  // A lazy image that waits for the viewport loads now, with
  // `update_from_microtask` after a microtask also if the document has it.
  void LoadDeferredImage(bool update_from_microtask = false);

  // That of an img, an image input, an SVG image or a video, null for another
  // element.
  static const ImageLoader* Of(const Element& element);

  // PaintTiming::DidInsertContent(), as `image` or the element with it came
  // into the document, or 0, as for one that is not the loader's.
  uint32_t FrameOfFirstPaint(const Resource& image) const {
    return &image == first_painted_image_.Get() ? frame_of_first_paint_ : 0;
  }
  // When the element's box has heard of `image`, or null. One that Blink had
  // before the Page has it heard at the end of that frame at the latest.
  base::TimeTicks TimeOfFirstPaint(const Resource& image) const {
    return &image == first_painted_image_.Get() ? time_of_first_paint_
                                                : base::TimeTicks();
  }
  // The element has come into a tree.
  void DidInsertElement();

  bool ImageComplete() const { return image_complete_; }
  Resource* GetContent() const { return image_content_.Get(); }
  bool HadError() const {
    return !failed_load_url_.empty() || redirect_blocked_;
  }
  // Whether an update, a load, a load or error event or a decode waits.
  bool HasPendingActivity() const;
  // Whether the image is available or still loading, as the HTML Standard's
  // "potentially available" has it.
  bool ImageIsPotentiallyAvailable() const;
  // The natural size divided by a density, as an SVG image of no natural
  // size has the default object size. 0 by 0 for no image.
  gfx::Size DensityCorrectedNaturalSize(float inverse_density) const;
  v8::Local<v8::Promise> Decode(bindings::ExceptionState& exception_state);

  // HTMLImageElement::StartLoadingImageDocument(): the next update takes
  // `content`, which an image document's loader feeds from its own response,
  // in place of a fetch.
  void SetImageForImageDocument(Resource& content) {
    image_content_for_image_document_ = &content;
  }

  // Drops the image, and the load or error event that waits.
  void ClearImage();

  // HTMLImageLoader::NoImageResourceToLoad(): an img or an image button with
  // no image to load shows its alternative text, unless that is empty.
  void NoImageResourceToLoad();

  // ResourceClient:
  void NotifyFinished(Resource& resource) override;
  void DataReceived(Resource& resource) override;
  bool MayShowImage() const override;
  ImageVisibility GetImageVisibility() const override;

 private:
  class LoadEventDelay;
  class DecodeRequest;

  enum class UpdateType {
    kAsync,
    kSync,
  };

  // The element whose image it loads.
  enum class ElementKind {
    kImg,
    kSvgImage,
    kInput,
    kObject,
    kEmbed,
    kVideo,
  };

  // Blink's LazyImageLoadState.
  enum class LazyImageLoadState {
    kNone,
    // Waits until it comes near the viewport.
    kDeferred,
    // Came near it, and loads.
    kFullImage,
  };

  void DoUpdateFromElement(UpdateFromElementBehavior behavior,
                           UpdateType update_type);
  void EnqueueImageLoadingMicroTask(UpdateFromElementBehavior behavior);
  void RunMicroTask(uint64_t task, UpdateFromElementBehavior behavior);
  void UpdateImageState(Resource* new_image_content);
  // Null for an element with no box of its image, as while `content` names
  // another one.
  LayoutImageResource* GetLayoutImageResource() const;
  void UpdateLayoutObject();
  void SetImageWithoutConsideringPendingLoadEvent(Resource* new_image_content);
  void NoteFirstPaint();
  void ClearFailedUrl() {
    failed_load_url_.clear();
    redirect_blocked_ = false;
  }
  GURL ImageSourceToUrl(const std::optional<std::u16string>& source) const;
  bool ShouldLoadImmediately(const GURL& url) const;
  // CanReuseFromListOfAvailableImages(): the document has the image of `url`
  // without an error, fetched as the element would fetch it.
  bool IsInListOfAvailableImages(const GURL& url) const;
  bool IsPluginElement() const {
    return kind_ == ElementKind::kObject || kind_ == ElementKind::kEmbed;
  }
  void QueuePendingErrorEvent();
  // Fires the error event that is pending from a task of `window`.
  void PostPendingErrorEvent(Window& window);
  void QueuePendingLoadEvent();
  void CancelPendingLoadEvent();
  void CancelPendingErrorEvent();
  void DispatchPendingEvent(uint64_t event, bool is_load);
  void DispatchDecodeRequestsIfComplete();
  void RejectPendingDecodes(UpdateType update_type = UpdateType::kAsync);
  void ProcessDecodeRequest(uint64_t request);
  // Ends the decode of `request` from a task of `window`.
  void PostDecodeRequestFinished(Window& window, DecodeRequest& request);
  // DecodeRequestFinished(): the decode that `id` dispatched has ended, and
  // resolves it if it is still among the requests.
  void DecodeRequestFinished(uint64_t id);
  bool IsDocumentActive() const;
  // What the element gives, as Blink asks it of Element and of
  // HTMLImageElement: the URL srcset chose or src for an img, href for an
  // SVG image, data for an object, src for an image input and an embed, poster
  // for a video, and the attributes of the request, which any element has.
  std::optional<std::u16string> ImageSourceURL() const;
  // LazyImageHelper::ShouldDeferImageLoad().
  bool ShouldDeferImageLoad() const;
  void DispatchLoadEvent();
  void DispatchErrorEvent();
  // HasPendingActivity(): the element stays while its image loads, while
  // its update microtask, a load or error event or a decode waits, as
  // Blink's ActiveScriptWrappable keeps it, so that a detached image whose
  // page holds only its promise or listeners still hears of its end; but
  // not once its window's context has gone, which ends what it waits for.
  void UpdateKeepAlive();
  // `window`, which the element loaded in, has gone, though the element may
  // have moved to another one's document since.
  void ContextDestroyed(const Window* window);
  class ScopedKeepAliveUpdate;

  cppgc::Member<Element> element_;
  const ElementKind kind_;
  CPPGC_PLUGIN_IGNORE(
      "UpdateKeepAlive() clears it, once the context goes at the latest.")
  cppgc::Persistent<Element> keep_alive_;
  // The last window that `keep_alive_` was set for.
  cppgc::WeakMember<Window> keep_alive_window_;
  cppgc::Member<Resource> image_content_;
  cppgc::Member<Resource> image_content_for_image_document_;
  // The URL whose load failed an access check, which is not loaded again
  // until src changes.
  std::u16string failed_load_url_;
  // Whether a redirect was blocked, whose target, which the Page does not
  // hear of, is the URL that failed, so that the source loads again.
  bool redirect_blocked_ = false;
  bool image_complete_ = true;
  // The image that the element shows in the document since that frame.
  cppgc::WeakMember<const Resource> first_painted_image_;
  uint32_t frame_of_first_paint_ = 0;
  base::TimeTicks time_of_first_paint_;
  // Whether the element has no box yet, which hears of the image as it comes.
  bool awaits_box_ = false;
  // When the element came into its tree, or got the loader.
  StyleChangeTask insertion_ = StyleChangeTask::Current();
  LazyImageLoadState lazy_image_load_state_ = LazyImageLoadState::kNone;
  bool suppress_error_events_ = false;
  // The microtask that waits to run "update the image data", by number.
  uint64_t pending_task_ = 0;
  uint64_t last_task_ = 0;
  // The tasks that wait to fire load or error, by number, 0 for none.
  uint64_t pending_load_event_ = 0;
  uint64_t pending_error_event_ = 0;
  uint64_t last_event_ = 0;
  // The window whose task fires the error, which the element may have left by
  // then. A move cancels a load event.
  cppgc::WeakMember<Window> error_event_window_;
  // What holds the document's load event back.
  std::unique_ptr<LoadEventDelay> delay_until_do_update_from_element_;
  std::unique_ptr<LoadEventDelay> delay_until_image_notify_finished_;
  std::unique_ptr<LoadEventDelay> delay_until_load_event_;
  std::unique_ptr<LoadEventDelay> delay_until_error_event_;
  HeapVector<DecodeRequest> decode_requests_;
  uint64_t last_decode_request_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_IMAGE_LOADER_H_
