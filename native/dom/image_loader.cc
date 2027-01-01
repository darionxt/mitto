// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2009 Apple Inc. All rights reserved.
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

#include "mitto/dom/image_loader.h"

#include <memory>
#include <tuple>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/data_images.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/element.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_elements.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_plugin_element.h"
#include "mitto/dom/html_video_element.h"
#include "mitto/dom/lazy_load_media_observer.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_image_element.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/ip_address_space.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/svg/layout_svg_image.h"
#include "ui/gfx/geometry/size_f.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {
namespace {

constexpr char16_t kCannotDecode[] = u"The source image cannot be decoded.";

// ConfigureRequest() and DoUpdateFromElement(): the attributes of the request,
// which Blink reads of any element.
CrossOriginAttribute CrossOriginOf(const Element& element) {
  const std::u16string* value = element.FindAttribute(u"crossorigin");
  return CrossOriginAttributeFromValue(
      value ? std::optional<std::u16string>(*value) : std::nullopt);
}

FetchReferrerPolicy ReferrerPolicyOf(const Element& element) {
  const std::u16string* value = element.FindAttribute(u"referrerpolicy");
  return value ? FetchReferrerPolicyFromStringWithLegacyKeywords(*value)
               : FetchReferrerPolicy::kDefault;
}

FetchPriorityHint FetchPriorityOf(const Element& element) {
  const std::u16string* value = element.FindAttribute(u"fetchpriority");
  return value ? FetchPriorityHintFromAttribute(*value)
               : FetchPriorityHint::kAuto;
}

// A microtask's closure, and the context it runs in.
struct Microtask {
  base::OnceClosure task;
  v8::Global<v8::Context> context;
};

// Runs `task` as a microtask, as Blink's EventLoop::EnqueueMicrotask() does,
// in the context that enqueues it: a checkpoint at the end of a task enters
// none for a microtask of C++.
void EnqueueMicrotask(base::OnceClosure task) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  auto microtask = std::make_unique<Microtask>();
  microtask->task = std::move(task);
  if (isolate->InContext()) {
    microtask->context.Reset(isolate, isolate->GetCurrentContext());
  }
  isolate->EnqueueMicrotask(
      [](void* data) {
        const std::unique_ptr<Microtask> held(static_cast<Microtask*>(data));
        v8::Isolate* const isolate = v8::Isolate::GetCurrent();
        const v8::HandleScope handle_scope(isolate);
        if (held->context.IsEmpty()) {
          std::move(held->task).Run();
          return;
        }
        const v8::Local<v8::Context> context = held->context.Get(isolate);
        const v8::Context::Scope context_scope(context);
        std::move(held->task).Run();
      },
      microtask.release());
}

// The window that the element's document is the active document of, or
// null for a document without one, such as one of createHTMLDocument().
Window* ActiveWindowOf(const Document& document) {
  Window* const window = document.DefaultView();
  if (!window || !window->HasContext() || &window->GetDocument() != &document) {
    return nullptr;
  }
  return window;
}

}  // namespace

// Blink's IncrementLoadEventDelayCount: holds a document's load event back
// while it lives, and lets it go when it goes.
class ImageLoader::LoadEventDelay {
 public:
  explicit LoadEventDelay(Document& document) : document_(&document) {
    document.IncrementLoadEventDelayCount();
  }

  LoadEventDelay(const LoadEventDelay&) = delete;
  LoadEventDelay& operator=(const LoadEventDelay&) = delete;

  ~LoadEventDelay() {
    if (Document* const document = document_.Get()) {
      document->DecrementLoadEventDelayCount();
    }
  }

  // Lets the load event go and checks it at once.
  void ClearAndCheckLoadEvent() {
    if (Document* const document = document_.Get()) {
      document->DecrementLoadEventDelayCountAndCheckLoadEvent();
    }
    document_ = nullptr;
  }

  // The element went to another document, which it holds back instead.
  void DocumentChanged(Document& new_document) {
    new_document.IncrementLoadEventDelayCount();
    if (Document* const document = document_.Get()) {
      document->DecrementLoadEventDelayCount();
    }
    document_ = &new_document;
  }

 private:
  cppgc::WeakPersistent<Document> document_;
};

// A promise of decode(), and how far it is.
class ImageLoader::DecodeRequest final
    : public cppgc::GarbageCollected<DecodeRequest> {
 public:
  enum State {
    kPendingMicrotask,
    kPendingLoad,
    kDispatched,
  };

  DecodeRequest(uint64_t id,
                v8::Isolate* isolate,
                v8::Local<v8::Promise::Resolver> resolver)
      : id_(id) {
    resolver_.Reset(isolate, resolver);
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(window_);
    visitor->Trace(resolver_);
  }

  uint64_t id() const { return id_; }
  State state() const { return state_; }
  void set_state(State state) { state_ = state; }
  bool settled() const { return resolver_.IsEmpty(); }
  // The window whose task brings the answer, once it is dispatched.
  const Window* window() const { return window_.Get(); }
  void set_window(Window* window) { window_ = window; }

  // Resolves or rejects it, in the resolver's context. Once that one's window
  // has gone it settles nothing, as Blink's ScriptPromiseResolver.
  void Settle(bool resolve) {
    SettleWith([resolve](v8::Isolate* isolate, v8::Local<v8::Context> context,
                         v8::Local<v8::Promise::Resolver> resolver) {
      if (resolve) {
        std::ignore = resolver->Resolve(context, v8::Undefined(isolate));
      } else {
        std::ignore = resolver->Reject(
            context, DOMException::Create(kCannotDecode, u"EncodingError")
                         ->ToV8(isolate));
      }
    });
  }
  // Rejects it from a task, as Blink's resolver does where script is forbidden,
  // unless the window goes before that.
  void RejectFromTask() {
    SettleWith([](v8::Isolate* isolate, v8::Local<v8::Context>,
                  v8::Local<v8::Promise::Resolver> resolver) {
      RejectWithDOMExceptionFromTask(isolate, resolver, "EncodingError",
                                     base::UTF16ToUTF8(kCannotDecode));
    });
  }

 private:
  template <typename Callback>
  void SettleWith(Callback settle) {
    if (resolver_.IsEmpty()) {
      return;
    }
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    const v8::Local<v8::Promise::Resolver> resolver = resolver_.Get(isolate);
    resolver_.Reset();
    v8::Local<v8::Context> context;
    if (!resolver->GetCreationContext(isolate).ToLocal(&context) ||
        bindings::IsContextGone(isolate, context)) {
      return;
    }
    const v8::Context::Scope context_scope(context);
    settle(isolate, context, resolver);
  }

  const uint64_t id_;
  State state_ = kPendingMicrotask;
  cppgc::WeakMember<Window> window_;
  v8::TracedReference<v8::Promise::Resolver> resolver_;
};

ImageLoader::ImageLoader(HTMLImageElement& element)
    : element_(&element), kind_(ElementKind::kImg) {}

ImageLoader::ImageLoader(SVGImageElement& element)
    : element_(&element), kind_(ElementKind::kSvgImage) {}

ImageLoader::ImageLoader(HTMLInputElement& element)
    : element_(&element), kind_(ElementKind::kInput) {}

ImageLoader::ImageLoader(HTMLPlugInElement& element)
    : element_(&element),
      kind_(element.HasHTMLTagName(u"object") ? ElementKind::kObject
                                              : ElementKind::kEmbed) {}

ImageLoader::ImageLoader(HTMLVideoElement& element)
    : element_(&element), kind_(ElementKind::kVideo) {}

ImageLoader::~ImageLoader() = default;

void ImageLoader::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(keep_alive_window_);
  visitor->Trace(error_event_window_);
  visitor->Trace(element_);
  visitor->Trace(image_content_);
  visitor->Trace(image_content_for_image_document_);
  visitor->Trace(first_painted_image_);
  visitor->Trace(decode_requests_);
}

bool ImageLoader::IsDocumentActive() const {
  return ActiveWindowOf(element_->GetDocument()) != nullptr;
}

bool ImageLoader::HasPendingActivity() const {
  // HasPendingEvent() or a microtask.
  return pending_task_ || pending_load_event_ || pending_error_event_ ||
         !decode_requests_.empty() ||
         (image_content_ && !image_complete_ &&
          lazy_image_load_state_ != LazyImageLoadState::kDeferred);
}

std::optional<std::u16string> ImageLoader::ImageSourceURL() const {
  switch (kind_) {
    case ElementKind::kImg:
      return static_cast<const HTMLImageElement&>(*element_).ImageSourceURL();
    case ElementKind::kSvgImage:
      return static_cast<const SVGImageElement&>(*element_).ImageSourceURL();
    case ElementKind::kInput:
    case ElementKind::kEmbed: {
      // Element::ImageSourceURL(): src.
      const std::u16string* const src = element_->FindAttribute(u"src");
      return src ? std::optional<std::u16string>(*src) : std::nullopt;
    }
    case ElementKind::kObject: {
      // HTMLObjectElement::ImageSourceURL(): data.
      const std::u16string* const data = element_->FindAttribute(u"data");
      return data ? std::optional<std::u16string>(*data) : std::nullopt;
    }
    case ElementKind::kVideo:
      return static_cast<const HTMLVideoElement&>(*element_).ImageSourceURL();
  }
  NOTREACHED();
}

bool ImageLoader::ShouldDeferImageLoad() const {
  // An img alone waits, and none where no script runs.
  Window* const window = element_->GetDocument().DefaultView();
  return kind_ == ElementKind::kImg &&
         static_cast<const HTMLImageElement&>(*element_)
             .HasLazyLoadingAttribute() &&
         window && window->CanExecuteScripts(/*about_to_execute=*/false);
}

void ImageLoader::DispatchLoadEvent() {
  // HTMLImageLoader's ShouldSkipEventDispatch(): a poster fires no events.
  if (kind_ == ElementKind::kVideo) {
    return;
  }
  if (IsPluginElement()) {
    // HTMLImageLoader::DispatchLoadEvent(): an object takes a status of 400
    // or more for an error.
    if (kind_ == ElementKind::kObject && image_content_->HttpStatus() >= 400) {
      DispatchErrorEvent();
      return;
    }
    static_cast<HTMLPlugInElement&>(*element_).DispatchLoadEvent();
    return;
  }
  if (kind_ == ElementKind::kInput) {
    static_cast<HTMLInputElement&>(*element_).DispatchLoadEvent();
    return;
  }
  if (kind_ == ElementKind::kSvgImage) {
    // SVGImageLoader::DispatchLoadEvent(): error for an image that failed,
    // and SVG's load event otherwise.
    if (image_content_->ErrorOccurred()) {
      DispatchErrorEvent();
      return;
    }
    static_cast<SVGImageElement&>(*element_)
        .SendSVGLoadEventToSelfAndAncestorChainIfPossible();
    return;
  }
  static_cast<HTMLImageElement&>(*element_).DispatchLoadEvent();
}

void ImageLoader::DispatchErrorEvent() {
  if (kind_ == ElementKind::kVideo) {
    return;
  }
  if (IsPluginElement()) {
    static_cast<HTMLPlugInElement&>(*element_).DispatchErrorEvent();
    return;
  }
  if (kind_ == ElementKind::kInput) {
    static_cast<HTMLInputElement&>(*element_).DispatchErrorEvent();
    return;
  }
  if (kind_ == ElementKind::kSvgImage) {
    static_cast<SVGImageElement&>(*element_).DispatchErrorEvent();
    return;
  }
  static_cast<HTMLImageElement&>(*element_).DispatchErrorEvent();
}

GURL ImageLoader::ImageSourceToUrl(
    const std::optional<std::u16string>& source) const {
  // No image for an inactive document, or a src that is missing or blank.
  if (!IsDocumentActive() || !source) {
    return GURL();
  }
  const std::u16string_view stripped = StripHTMLSpaces(*source);
  if (stripped.empty()) {
    return GURL();
  }
  // A copy in the shadow tree of a <use> has the URL of its element.
  return OriginatingTreeScopeOf(*element_).GetDocument().CompleteUrl(stripped);
}

bool ImageLoader::ShouldLoadImmediately(const GURL& url) const {
  // An object's and an embed's image and a video's poster load at once, with no
  // microtask.
  return IsInListOfAvailableImages(url) || IsPluginElement() ||
         kind_ == ElementKind::kVideo;
}

bool ImageLoader::IsInListOfAvailableImages(const GURL& url) const {
  if (!url.is_valid()) {
    return false;
  }
  const Document& document = element_->GetDocument();
  const bool is_data_url = url.SchemeIs(url::kDataScheme);
  DataImage image;
  if (is_data_url) {
    image = FindDataImage(document, url);
  } else if (const ResourceFetcher* const fetcher =
                 document.ExistingFetcher()) {
    image.first = fetcher->CachedResource(url);
  }
  if (!image.first || image.first->ErrorOccurred()) {
    return false;
  }
  // Blink's one resource has yet to load if it waits in another document, where
  // a new one of this document's would be there at once.
  if (is_data_url && !image.is_loaded && image.requestor != &document) {
    return false;
  }
  // The list of available images' tuple matching: an image fetched with
  // credentials only for its own origin takes a crossorigin of anonymous. That
  // of a data: URL goes by the origin that asked for it first.
  const CrossOriginAttribute cross_origin = CrossOriginOf(*element_);
  if (cross_origin != CrossOriginAttribute::kNotSet &&
      !(is_data_url ? document.GetOrigin().IsSameOriginWith(
                          image.requestor->GetOrigin())
                    : document.GetOrigin().IsSameOriginWith(url))) {
    return false;
  }
  return !(image.first->Credentials() == FetchCredentialsMode::kSameOrigin &&
           cross_origin != CrossOriginAttribute::kAnonymous);
}

bool ImageLoader::ImageIsPotentiallyAvailable() const {
  if (lazy_image_load_state_ == LazyImageLoadState::kDeferred) {
    return true;
  }
  const bool image_has_loaded = image_content_ &&
                                !image_content_->IsLoading() &&
                                !image_content_->ErrorOccurred();
  const bool has_pending_activity =
      (image_content_ && !image_complete_) || pending_load_event_ ||
      pending_error_event_ || !decode_requests_.empty() || pending_task_;
  const std::optional<std::u16string> source = ImageSourceURL();
  const bool image_still_loading = !image_has_loaded && has_pending_activity &&
                                   !pending_error_event_ && source &&
                                   !source->empty();
  return (image_has_loaded && image_content_->HasImage()) ||
         image_still_loading;
}

// Updates the keep-alive once the entry point that made it returns.
class ImageLoader::ScopedKeepAliveUpdate {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit ScopedKeepAliveUpdate(ImageLoader& loader) : loader_(loader) {}
  ScopedKeepAliveUpdate(const ScopedKeepAliveUpdate&) = delete;
  ScopedKeepAliveUpdate& operator=(const ScopedKeepAliveUpdate&) = delete;
  ~ScopedKeepAliveUpdate() { loader_.UpdateKeepAlive(); }

 private:
  ImageLoader& loader_;
};

void ImageLoader::UpdateKeepAlive() {
  // ActiveScriptWrappableBase::IsContextDestroyed(): nothing keeps an element
  // of a document that is no window's active one with a context, as the old
  // document of a navigation is.
  Window* const window = ActiveWindowOf(element_->GetDocument());
  const bool pending = window && HasPendingActivity();
  if (!pending) {
    keep_alive_.Clear();
    return;
  }
  keep_alive_ = element_.Get();
  if (keep_alive_window_.Get() != window) {
    keep_alive_window_ = window;
    window->AddContextDestroyedCallback(base::BindOnce(
        [](const cppgc::WeakPersistent<ImageLoader>& loader,
           const cppgc::WeakPersistent<Window>& window) {
          if (loader) {
            loader->ContextDestroyed(window.Get());
          }
        },
        cppgc::WeakPersistent<ImageLoader>(this),
        cppgc::WeakPersistent<Window>(window)));
  }
}

void ImageLoader::ContextDestroyed(const Window* window) {
  // The window's tasks go with it, but Chrome still fires the error event of an
  // element that has moved, and its compositor still ends a decode. Both wait
  // again, in the window that the element is in now.
  Window* const current = ActiveWindowOf(element_->GetDocument());
  if (current && current->GetTasks()) {
    if (pending_error_event_ && error_event_window_.Get() == window) {
      PostPendingErrorEvent(*current);
    }
    for (size_t i = 0; i < decode_requests_.size(); ++i) {
      DecodeRequest* const request = decode_requests_[i];
      if (request->state() == DecodeRequest::kDispatched &&
          request->window() == window) {
        PostDecodeRequestFinished(*current, *request);
      }
    }
  }
  // A fetch that the navigation cancelled tells the loader nothing more. An
  // element that has moved to another window's document since stays while it
  // loads there.
  UpdateKeepAlive();
}

void ImageLoader::UpdateFromElement(UpdateFromElementBehavior behavior) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  if (!IsDocumentActive()) {
    return;
  }
  const std::optional<std::u16string> source = ImageSourceURL();
  suppress_error_events_ = behavior == kUpdateSizeChanged;
  if (behavior == kUpdateIgnorePreviousError) {
    ClearFailedUrl();
  }
  if (!failed_load_url_.empty() && source == failed_load_url_) {
    return;
  }
  // An image document's img takes the document's own response, as Blink's
  // ImageDocumentParser feeds it, and fetches nothing.
  if (Resource* const content = image_content_for_image_document_.Get()) {
    image_content_for_image_document_ = nullptr;
    SetImageWithoutConsideringPendingLoadEvent(content);
    return;
  }
  // A microtask that waits is dropped: the image loads now, or the microtask
  // starts again.
  if (pending_task_) {
    pending_task_ = 0;
    delay_until_do_update_from_element_.reset();
  }
  const GURL url = ImageSourceToUrl(source);
  if (ShouldLoadImmediately(url) && behavior != kUpdateFromMicrotask) {
    DoUpdateFromElement(behavior, UpdateType::kSync);
    return;
  }
  // img.src = ''; img.src = '...' clears the image down before a load ends.
  if (!source || source->empty()) {
    if (image_content_) {
      image_content_->RemoveClient(this);
    }
    image_content_ = nullptr;
    image_complete_ = true;
    delay_until_image_notify_finished_.reset();
    if (lazy_image_load_state_ != LazyImageLoadState::kNone) {
      LazyLoadMediaObserver::StopMonitoring(*element_);
      lazy_image_load_state_ = LazyImageLoadState::kNone;
    }
  } else {
    image_complete_ = false;
  }
  EnqueueImageLoadingMicroTask(behavior);
}

void ImageLoader::EnqueueImageLoadingMicroTask(
    UpdateFromElementBehavior behavior) {
  const uint64_t task = ++last_task_;
  pending_task_ = task;
  EnqueueMicrotask(base::BindOnce(
      [](const cppgc::WeakPersistent<ImageLoader>& loader, uint64_t task,
         UpdateFromElementBehavior behavior) {
        if (loader) {
          loader->RunMicroTask(task, behavior);
        }
      },
      cppgc::WeakPersistent<ImageLoader>(this), task, behavior));
  delay_until_do_update_from_element_ =
      std::make_unique<LoadEventDelay>(element_->GetDocument());
}

void ImageLoader::RunMicroTask(uint64_t task,
                               UpdateFromElementBehavior behavior) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  if (task != pending_task_) {
    return;
  }
  DoUpdateFromElement(behavior, UpdateType::kAsync);
}

void ImageLoader::DoUpdateFromElement(UpdateFromElementBehavior behavior,
                                      UpdateType update_type) {
  pending_task_ = 0;
  // Lets the load event go when this returns.
  const std::unique_ptr<LoadEventDelay> load_delay =
      std::move(delay_until_do_update_from_element_);
  Document& document = element_->GetDocument();
  if (!IsDocumentActive()) {
    ClearImage();
    return;
  }
  const std::optional<std::u16string> source = ImageSourceURL();
  const GURL url = ImageSourceToUrl(source);
  Resource* new_image_content = nullptr;
  bool failed_in_fetcher = false;
  if (url.is_valid() && !url.is_empty()) {
    FetchParameters params;
    params.url = url;
    params.type = ResourceType::kImage;
    switch (CrossOriginOf(*element_)) {
      case CrossOriginAttribute::kNotSet:
        break;
      case CrossOriginAttribute::kAnonymous:
        params.mode = FetchMode::kCors;
        params.credentials = FetchCredentialsMode::kSameOrigin;
        break;
      case CrossOriginAttribute::kUseCredentials:
        params.mode = FetchMode::kCors;
        params.credentials = FetchCredentialsMode::kInclude;
        break;
    }
    params.referrer_policy = ReferrerPolicyOf(*element_);
    // An img in a picture or with a srcset, whose request context is
    // IMAGE_SET.
    const Node* const parent = element_->ParentNode();
    params.image_set =
        (parent && parent->IsElementNode() &&
         static_cast<const Element*>(parent)->HasHTMLTagName(u"picture")) ||
        element_->HasAttribute(u"srcset");
    // An object's or an embed's skips service workers, and one that none of
    // those chose has the element's destination and request context.
    params.skip_service_worker = IsPluginElement();
    if (!params.image_set && IsPluginElement()) {
      params.plugin_destination = kind_ == ElementKind::kObject
                                      ? FetchDestination::kObject
                                      : FetchDestination::kEmbed;
    }
    params.initiator_name = element_->LocalName();
    params.priority_hint = FetchPriorityOf(*element_);
    if (behavior != kUpdateForcedReload &&
        lazy_image_load_state_ != LazyImageLoadState::kFullImage &&
        ShouldDeferImageLoad()) {
      lazy_image_load_state_ = LazyImageLoadState::kDeferred;
      // One of a data: URL that a document of the process has loaded is there
      // at once, as from Blink's memory cache.
      params.defer_image_load = !url.SchemeIs(url::kDataScheme) ||
                                !FindDataImage(document, url).is_loaded;
    }
    // A once-deferred lazy image does not hold the load event back, as
    // FetchParameters::SetLazyImageNonBlocking() lets it go.
    params.load_blocking =
        lazy_image_load_state_ != LazyImageLoadState::kFullImage;
    // The document's window asks for it, as Blink's fetcher of the document
    // does, and not the window whose script set the source, which may have
    // gone.
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    v8::Local<v8::Context> context;
    if (document.DefaultView()->V8Context(isolate).ToLocal(&context)) {
      const v8::Context::Scope context_scope(context);
      new_image_content = document.Fetcher().RequestResource(params);
    }
    ClearFailedUrl();
  } else {
    // A src that is no URL, as one of only spaces, fires error; none does
    // not.
    if (source) {
      // One that does not resolve, such as //[, goes to the fetcher as the
      // text that Blink's KURL keeps of it, which blocks it as an access
      // check, so it is the URL that failed, and currentSrc gives the source.
      const std::u16string_view stripped = StripHTMLSpaces(*source);
      if (IsDocumentActive() && !stripped.empty()) {
        const std::string unresolved = document.UnresolvedUrlSpec(stripped);
        if (!unresolved.empty()) {
          failed_load_url_ = base::UTF8ToUTF16(unresolved);
          failed_in_fetcher = true;
        }
      }
      QueuePendingErrorEvent();
    }
    NoImageResourceToLoad();
  }
  Resource* const old_image_content = image_content_.Get();
  if (old_image_content != new_image_content) {
    RejectPendingDecodes(update_type);
  }
  if (auto* const layout_image =
          DynamicTo<LayoutImage>(element_->GetLayoutObject());
      layout_image && behavior == kUpdateSizeChanged &&
      new_image_content == old_image_content) {
    // Only its density may be another one, and it does not load again.
    layout_image->NaturalSizeChanged();
    RunStyleChangeCallbacks();
    return;
  }
  CancelPendingLoadEvent();
  // The error of a load that this one cancels goes, but not the error just
  // queued for no image.
  if (pending_error_event_ && new_image_content) {
    CancelPendingErrorEvent();
  }
  UpdateImageState(new_image_content);
  UpdateLayoutObject();
  if (new_image_content) {
    // A resource that has ended tells the loader at once.
    new_image_content->AddClient(this);
  }
  if (old_image_content) {
    old_image_content->RemoveClient(this);
  }
  // HTMLImageLoader::ImageNotifyFinished(): the resource that the fetcher
  // failed for a URL that does not resolve has the element show its fallback
  // content, as any failed load does.
  if (failed_in_fetcher) {
    if (kind_ == ElementKind::kImg) {
      static_cast<HTMLImageElement&>(*element_).OnImageLoadComplete();
    } else if (kind_ == ElementKind::kInput) {
      static_cast<HTMLInputElement&>(*element_).EnsureFallbackContent();
    } else if (kind_ == ElementKind::kObject) {
      static_cast<HTMLObjectElement&>(*element_).RenderFallbackContent(
          /*dispatch_error=*/false);
    }
  }
}

void ImageLoader::UpdateImageState(Resource* new_image_content) {
  image_content_ = new_image_content;
  image_complete_ = !new_image_content;
  if (!new_image_content) {
    first_painted_image_ = nullptr;
  }
  if (lazy_image_load_state_ == LazyImageLoadState::kDeferred) {
    if (!new_image_content) {
      LazyLoadMediaObserver::StopMonitoring(*element_);
      lazy_image_load_state_ = LazyImageLoadState::kNone;
    } else if (new_image_content->IsLoaded()) {
      // It waits no more, nor for another source later.
      LazyLoadMediaObserver::StopMonitoring(*element_);
      lazy_image_load_state_ = LazyImageLoadState::kFullImage;
      EnqueueImageLoadingMicroTask(kUpdateNormal);
    } else {
      LazyLoadMediaObserver::StartMonitoring(*element_);
    }
  }
  delay_until_image_notify_finished_.reset();
}

LayoutImageResource* ImageLoader::GetLayoutImageResource() const {
  LayoutObject* const layout_object = element_->GetLayoutObject();
  if (const auto* const svg_image = DynamicTo<LayoutSVGImage>(layout_object)) {
    return svg_image->ImageResource();
  }
  const auto* const layout_image = DynamicTo<LayoutImage>(layout_object);
  // An image of the style doesn't belong to the loader.
  return layout_image && !layout_image->IsGeneratedContent()
             ? layout_image->ImageResource()
             : nullptr;
}

bool ImageLoader::MayShowImage() const {
  // SVG's image is never visible (LayoutImageResource::GetImageVisibility()).
  return element_->IsConnected() && kind_ != ElementKind::kSvgImage;
}

ImageVisibility ImageLoader::GetImageVisibility() const {
  const LayoutImageResource* const image_resource = GetLayoutImageResource();
  return image_resource ? image_resource->GetImageVisibility()
                        : ImageVisibility::kNotVisible;
}

void ImageLoader::OnAttachLayoutTree() {
  if (std::exchange(awaits_box_, false)) {
    time_of_first_paint_ = base::TimeTicks::Now();
  }
  LayoutImageResource* const image_resource = GetLayoutImageResource();
  if (image_resource && !image_resource->HasImage()) {
    image_resource->SetImageResource(image_content_.Get());
  }
}

// static
const ImageLoader* ImageLoader::Of(const Element& element) {
  if (element.HasHTMLTagName(u"img")) {
    return static_cast<const HTMLImageElement&>(element).GetImageLoader();
  }
  if (element.HasHTMLTagName(u"input")) {
    return static_cast<const HTMLInputElement&>(element).GetImageLoader();
  }
  if (element.HasHTMLTagName(u"video")) {
    return static_cast<const HTMLVideoElement&>(element).GetImageLoader();
  }
  return IsSVGElementNamed(&element, u"image")
             ? static_cast<const SVGImageElement&>(element).GetImageLoader()
             : nullptr;
}

void ImageLoader::DidInsertElement() {
  first_painted_image_ = nullptr;
  awaits_box_ = false;
  insertion_ = StyleChangeTask::Current();
  // One that is still to come says so itself.
  if (image_content_ && image_complete_) {
    NoteFirstPaint();
  }
}

void ImageLoader::NoteFirstPaint() {
  PaintTiming* const timing = element_->IsConnected()
                                  ? element_->GetDocument().GetPaintTiming()
                                  : nullptr;
  if (timing) {
    first_painted_image_ = image_content_.Get();
    frame_of_first_paint_ = timing->DidInsertContent();
    time_of_first_paint_ = base::TimeTicks::Now();
    awaits_box_ = !element_->GetLayoutObject() &&
                  !timing->MayHaveLeftOutFrameSince(insertion_);
  }
}

void ImageLoader::UpdateLayoutObject() {
  LayoutImageResource* const image_resource = GetLayoutImageResource();
  if (!image_resource) {
    return;
  }
  // Only update the layoutObject if it doesn't have an image or if what we have
  // is a complete image. This prevents flickering in the case where a dynamic
  // change is happening between two images.
  const Resource* const cached_image = image_resource->CachedImage();
  if (image_content_ != cached_image && (image_complete_ || !cached_image)) {
    image_resource->SetImageResource(image_content_.Get());
    RunStyleChangeCallbacks();
  }
}

void ImageLoader::DataReceived(Resource& resource) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  // ImageLoader::ImageChanged(): from the first data of a load on, the image
  // holds the document's load event back until it notifies its end, as the
  // fetch does before, unless it is one that lazy loading let go.
  if (&resource != image_content_.Get() || image_complete_ ||
      !resource.IsLoading() || delay_until_image_notify_finished_ ||
      !IsDocumentActive() ||
      lazy_image_load_state_ == LazyImageLoadState::kDeferred) {
    return;
  }
  delay_until_image_notify_finished_ =
      std::make_unique<LoadEventDelay>(element_->GetDocument());
}

void ImageLoader::SetImageWithoutConsideringPendingLoadEvent(
    Resource* new_image_content) {
  Resource* const old_image_content = image_content_.Get();
  if (new_image_content == old_image_content) {
    return;
  }
  CancelPendingLoadEvent();
  CancelPendingErrorEvent();
  UpdateImageState(new_image_content);
  if (new_image_content) {
    new_image_content->AddClient(this);
  }
  if (old_image_content) {
    old_image_content->RemoveClient(this);
  }
}

void ImageLoader::ClearImage() {
  SetImageWithoutConsideringPendingLoadEvent(nullptr);
}

void ImageLoader::NoImageResourceToLoad() {
  if (kind_ != ElementKind::kImg && kind_ != ElementKind::kInput) {
    return;
  }
  // Blink would show the fallback content without an alternative text too, if
  // not for the tests that go by it.
  const std::optional<std::u16string> alt_text =
      static_cast<const HTMLElement&>(*element_).AltText();
  if (!alt_text || alt_text->empty()) {
    return;
  }
  if (kind_ == ElementKind::kImg) {
    static_cast<HTMLImageElement&>(*element_).EnsureFallbackContent();
  } else {
    static_cast<HTMLInputElement&>(*element_).EnsureFallbackContent();
  }
}

void ImageLoader::NotifyFinished(Resource& resource) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  if (&resource != image_content_.Get() || image_complete_) {
    return;
  }
  // One that waits for the viewport has the data of a load that another element
  // started, but tells of it only once it has come near.
  if (lazy_image_load_state_ == LazyImageLoadState::kDeferred) {
    return;
  }
  image_complete_ = true;
  // An image that the document had already shows in its place from now on,
  // unless it has shown there all along, as after `img.src = img.src`.
  if (first_painted_image_ != &resource) {
    NoteFirstPaint();
  }
  UpdateLayoutObject();
  DispatchDecodeRequestsIfComplete();
  if (resource.ErrorOccurred()) {
    CancelPendingLoadEvent();
    // A CORS check that fails is an access check, and so are Local Network
    // Access and what blocks a request: the URL that failed does not load
    // again until src changes. That is where the last redirect led, so a URL
    // that redirects there loads again. What blocks a redirect is an access
    // check too. A body that its digest contradicts passed any such check, and
    // its URL loads again.
    if (resource.NetError() == kBlockedByClient && !resource.IsBlocked()) {
      redirect_blocked_ = true;
    } else if (resource.LoadFailed() && resource.PassedUnencodedDigests() &&
               (resource.Mode() == FetchMode::kCors || resource.IsBlocked() ||
                network::IsLocalNetworkAccessError(resource.NetError()))) {
      // One that was blocked has gone nowhere.
      const GURL& failed = resource.RequestedUrl().is_empty()
                               ? resource.Url()
                               : resource.RequestedUrl();
      failed_load_url_ = base::UTF8ToUTF16(failed.spec());
    }
    QueuePendingErrorEvent();
  } else {
    QueuePendingLoadEvent();
  }
  delay_until_image_notify_finished_.reset();
  // HTMLImageLoader::ImageNotifyFinished(): an img and an image input show
  // their alternative text for an image that failed, and the image otherwise.
  if (kind_ == ElementKind::kImg) {
    static_cast<HTMLImageElement&>(*element_).OnImageLoadComplete();
  }
  if (kind_ == ElementKind::kInput) {
    auto& input = static_cast<HTMLInputElement&>(*element_);
    if (resource.ErrorOccurred()) {
      input.EnsureFallbackContent();
    } else {
      input.EnsurePrimaryContent();
    }
  }
  // And an object shows its fallback content for an image that failed or
  // whose status is 400 or more, with no error of its own: the loader's
  // fires, unless the response's type is no image's, which the object loads
  // as its type instead.
  if (kind_ == ElementKind::kObject &&
      (resource.ErrorOccurred() || resource.HttpStatus() >= 400)) {
    static_cast<HTMLObjectElement&>(*element_).RenderFallbackContent(
        /*dispatch_error=*/false);
  }
}

void ImageLoader::QueuePendingErrorEvent() {
  // Not for a change of the environment.
  if (suppress_error_events_) {
    return;
  }
  Window* const window = ActiveWindowOf(element_->GetDocument());
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  // One that waits already gives way to this one.
  CancelPendingErrorEvent();
  pending_error_event_ = ++last_event_;
  delay_until_error_event_ =
      std::make_unique<LoadEventDelay>(element_->GetDocument());
  PostPendingErrorEvent(*window);
}

void ImageLoader::PostPendingErrorEvent(Window& window) {
  error_event_window_ = &window;
  window.GetTasks()->PostTask(
      TaskType::kDOMManipulation,
      base::BindOnce(
          [](const cppgc::WeakPersistent<ImageLoader>& loader, uint64_t event) {
            if (loader) {
              loader->DispatchPendingEvent(event, /*is_load=*/false);
            }
          },
          cppgc::WeakPersistent<ImageLoader>(this), pending_error_event_));
}

void ImageLoader::QueuePendingLoadEvent() {
  Window* const window = ActiveWindowOf(element_->GetDocument());
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  const uint64_t event = ++last_event_;
  pending_load_event_ = event;
  delay_until_load_event_ =
      std::make_unique<LoadEventDelay>(element_->GetDocument());
  tasks->PostTask(
      TaskType::kDOMManipulation,
      base::BindOnce(
          [](const cppgc::WeakPersistent<ImageLoader>& loader, uint64_t event) {
            if (loader) {
              loader->DispatchPendingEvent(event, /*is_load=*/true);
            }
          },
          cppgc::WeakPersistent<ImageLoader>(this), event));
}

void ImageLoader::CancelPendingLoadEvent() {
  pending_load_event_ = 0;
  delay_until_load_event_.reset();
}

void ImageLoader::CancelPendingErrorEvent() {
  pending_error_event_ = 0;
  delay_until_error_event_.reset();
}

void ImageLoader::DispatchPendingEvent(uint64_t event, bool is_load) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  uint64_t& pending = is_load ? pending_load_event_ : pending_error_event_;
  if (!event || event != pending) {
    return;
  }
  pending = 0;
  std::unique_ptr<LoadEventDelay> delay =
      std::move(is_load ? delay_until_load_event_ : delay_until_error_event_);
  if (is_load) {
    if (!image_content_) {
      return;
    }
    DispatchLoadEvent();
  } else {
    DispatchErrorEvent();
  }
  // The document's load event is checked at once.
  if (delay) {
    delay->ClearAndCheckLoadEvent();
  }
}

void ImageLoader::LoadDeferredImage(bool update_from_microtask) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  if (lazy_image_load_state_ != LazyImageLoadState::kDeferred) {
    return;
  }
  lazy_image_load_state_ = LazyImageLoadState::kFullImage;
  UpdateFromElement(update_from_microtask ? kUpdateFromMicrotask
                                          : kUpdateNormal);
}

void ImageLoader::ElementDidMoveToNewDocument() {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  Document& document = element_->GetDocument();
  if (delay_until_do_update_from_element_) {
    delay_until_do_update_from_element_->DocumentChanged(document);
  }
  if (delay_until_image_notify_finished_) {
    delay_until_image_notify_finished_->DocumentChanged(document);
  }
  ClearFailedUrl();
  // The load that these wait for ends here. In Chrome the update that follows
  // takes the same image from the memory cache at once, which rejects them from
  // a task, as no script may run while a node moves. One whose microtask has
  // not run goes with them, unless it can only mean the next image.
  const bool is_loading = image_content_ && !image_complete_;
  for (size_t i = 0; i < decode_requests_.size(); ++i) {
    DecodeRequest* const request = decode_requests_[i];
    if (request->state() == DecodeRequest::kPendingLoad ||
        (is_loading && request->state() == DecodeRequest::kPendingMicrotask)) {
      request->RejectFromTask();
    }
  }
  decode_requests_.EraseIf(
      [](DecodeRequest* request) { return request->settled(); });
  ClearImage();
}

gfx::Size ImageLoader::DensityCorrectedNaturalSize(
    float inverse_density) const {
  if (!image_content_ || !image_content_->HasImage() ||
      image_content_->ErrorOccurred()) {
    return gfx::Size();
  }
  const ImageHeader& image = *image_content_->Image();
  if (image.kind == ImageHeader::Kind::kSvg) {
    // Only natural dimensions scale; the default object size does not.
    NaturalSizingInfo sizing_info = image.sizing;
    sizing_info.size.Scale(inverse_density);
    static constexpr gfx::SizeF kDefaultObjectSize(300, 150);
    return ToRoundedSize(PhysicalSize::FromSizeFFloor(
        ConcreteObjectSize(sizing_info, kDefaultObjectSize)));
  }
  PhysicalSize natural_size(image.Size(kRespectImageOrientation));
  natural_size.Scale(inverse_density);
  return gfx::Size(natural_size.width.ToInt(), natural_size.height.ToInt());
}

v8::Local<v8::Promise> ImageLoader::Decode(
    bindings::ExceptionState& exception_state) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // The image's own realm, whose ScriptState Blink's bindings pass.
  const v8::Local<v8::Context> context =
      bindings::ReceiverRealmScope::CreationContext(isolate);
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver)) {
    return v8::Local<v8::Promise>();
  }
  // A document that has gone, as an img of a frame that went, rejects at
  // once, and so does an image of such a frame that has moved out of it.
  if (!element_->GetDocument().DefaultView() ||
      bindings::IsContextGone(isolate, context)) {
    exception_state.ThrowDOMException("EncodingError",
                                      "The source image cannot be decoded.");
    return v8::Local<v8::Promise>();
  }
  const uint64_t id = ++last_decode_request_;
  decode_requests_.push_back(
      bindings::MakeGarbageCollected<DecodeRequest>(id, isolate, resolver));
  EnqueueMicrotask(base::BindOnce(
      [](const cppgc::WeakPersistent<ImageLoader>& loader, uint64_t id) {
        if (loader) {
          loader->ProcessDecodeRequest(id);
        }
      },
      cppgc::WeakPersistent<ImageLoader>(this), id));
  return resolver->GetPromise();
}

void ImageLoader::ProcessDecodeRequest(uint64_t id) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  for (size_t i = 0; i < decode_requests_.size(); ++i) {
    DecodeRequest* const request = decode_requests_[i];
    if (request->id() == id) {
      if (request->state() != DecodeRequest::kPendingMicrotask) {
        return;
      }
      request->set_state(DecodeRequest::kPendingLoad);
      DispatchDecodeRequestsIfComplete();
      return;
    }
  }
}

void ImageLoader::DispatchDecodeRequestsIfComplete() {
  if (!image_complete_) {
    return;
  }
  if (!IsDocumentActive() || !image_content_ ||
      image_content_->ErrorOccurred()) {
    RejectPendingDecodes();
    return;
  }
  // The Page decodes no pixels: a request that waits for the load resolves,
  // from a task, as the compositor's decode answers it later. An SVG image
  // needs no decode and resolves at once.
  const bool is_svg = image_content_->HasImage() &&
                      image_content_->Image()->kind == ImageHeader::Kind::kSvg;
  Window* const window = ActiveWindowOf(element_->GetDocument());
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  CPPGC_PLUGIN_IGNORE("|decode_requests_| holds each until it has finished.")
  std::vector<DecodeRequest*> to_resolve;
  for (size_t i = 0; i < decode_requests_.size(); ++i) {
    DecodeRequest* const request = decode_requests_[i];
    if (request->state() == DecodeRequest::kPendingLoad) {
      request->set_state(DecodeRequest::kDispatched);
      to_resolve.push_back(request);
    }
  }
  for (DecodeRequest* request : to_resolve) {
    if (is_svg || !tasks) {
      DecodeRequestFinished(request->id());
      continue;
    }
    PostDecodeRequestFinished(*window, *request);
  }
}

void ImageLoader::PostDecodeRequestFinished(Window& window,
                                            DecodeRequest& request) {
  // It stays among the requests until the answer comes, so that a source
  // change before then rejects it.
  request.set_window(&window);
  window.GetTasks()->PostTask(
      TaskType::kInternalDefault,
      base::BindOnce(
          [](const cppgc::WeakPersistent<ImageLoader>& loader, uint64_t id) {
            if (loader) {
              loader->DecodeRequestFinished(id);
            }
          },
          cppgc::WeakPersistent<ImageLoader>(this), request.id()));
}

void ImageLoader::DecodeRequestFinished(uint64_t id) {
  const ScopedKeepAliveUpdate keep_alive_update(*this);
  for (size_t i = 0; i < decode_requests_.size(); ++i) {
    DecodeRequest* const request = decode_requests_[i];
    if (request->id() != id) {
      continue;
    }
    const cppgc::Persistent<DecodeRequest> settled(request);
    decode_requests_.EraseIf(
        [id](DecodeRequest* item) { return item->id() == id; });
    settled->Settle(/*resolve=*/true);
    return;
  }
}

void ImageLoader::RejectPendingDecodes(UpdateType update_type) {
  // A request whose microtask has not run waits for it, as it may act on the
  // next image, unless the update is synchronous, which conceptually came
  // after it. This list holds the others once they are off the loader's.
  HeapValueVector<cppgc::Member<DecodeRequest>> rejected;
  for (size_t i = 0; i < decode_requests_.size(); ++i) {
    DecodeRequest* const request = decode_requests_[i];
    if (update_type == UpdateType::kAsync &&
        request->state() == DecodeRequest::kPendingMicrotask) {
      continue;
    }
    rejected.push_back(request);
  }
  decode_requests_.EraseIf([update_type](DecodeRequest* request) {
    return !(update_type == UpdateType::kAsync &&
             request->state() == DecodeRequest::kPendingMicrotask);
  });
  for (DecodeRequest* request : rejected) {
    request->Settle(/*resolve=*/false);
  }
}

}  // namespace mitto
