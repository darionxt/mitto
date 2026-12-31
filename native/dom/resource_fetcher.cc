// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// Copyright 2023 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2010, 2011 Apple Inc. All rights reserved.
//           (C) 2007 Graham Dennis (graham.dennis@gmail.com)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/resource_fetcher.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/data_images.h"
#include "mitto/dom/data_url.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/local_scheme_fetch.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/resource_load_scheduler.h"
#include "mitto/dom/style_images.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/dom/xsl_style_sheet_resource.h"
#include "mitto/encoding/content_type.h"
#include "mitto/header_rules.h"
#include "mitto/mime_types.h"
#include "mitto/url_user_info.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// net::ERR_INVALID_URL and ERR_ABORTED, which the Page program, with no //net,
// cannot name.
constexpr int kInvalidUrl = -300;
constexpr int kAborted = -3;

// Blink's kSmallImageMaxSize: an image of at most this many square pixels
// by its attributes is small, and gets no boost.
constexpr float kSmallImageMaxSize = 10000;
// kBoostedImageTarget: how many images the preload scanner finds that get a
// boost.
constexpr int kBoostedImageTarget = 5;

// TypeToPriority().
FetchPriority TypeToPriority(ResourceType type) {
  switch (type) {
    case ResourceType::kCSSStyleSheet:
    case ResourceType::kFont:
      return FetchPriority::kVeryHigh;
    case ResourceType::kScript:
    case ResourceType::kRaw:
    case ResourceType::kXSLStyleSheet:
      return FetchPriority::kHigh;
    case ResourceType::kImage:
    case ResourceType::kSVGDocument:
    case ResourceType::kTextTrack:
      return FetchPriority::kLow;
    case ResourceType::kLinkPrefetch:
      return FetchPriority::kVeryLow;
  }
}

// AdjustPriorityWithPriorityHintAndRenderBlocking().
FetchPriority AdjustPriorityWithPriorityHintAndRenderBlocking(
    FetchPriority priority,
    ResourceType type,
    FetchPriorityHint hint,
    bool render_blocking) {
  switch (hint) {
    case FetchPriorityHint::kAuto:
      break;
    case FetchPriorityHint::kHigh:
      priority = std::max(priority, FetchPriority::kHigh);
      break;
    case FetchPriorityHint::kLow:
      // Early render-blocking CSS goes down to kHigh only.
      if (type == ResourceType::kCSSStyleSheet &&
          priority == FetchPriority::kVeryHigh) {
        priority = FetchPriority::kHigh;
      } else {
        priority = std::min(priority, FetchPriority::kLow);
      }
      break;
  }
  if (render_blocking) {
    priority = std::max(priority, FetchPriority::kHigh);
  }
  return priority;
}

// ComputeLoadPriority() of an image that a layout has found in the view or
// not.
FetchPriority ImagePriority(bool is_visible, FetchPriorityHint hint) {
  return AdjustPriorityWithPriorityHintAndRenderBlocking(
      is_visible ? FetchPriority::kHigh : TypeToPriority(ResourceType::kImage),
      ResourceType::kImage, hint, /*render_blocking=*/false);
}

// Whether the Session would go on with `image` at a higher priority in the
// view.
bool CanRaiseImage(const Resource& image) {
  return image.Url().SchemeIsHTTPOrHTTPS() &&
         ImagePriority(/*is_visible=*/true, image.PriorityHint()) >
             image.Priority();
}

// ResourceFetcher::DetermineRequestContext() of a resource of `params`: a
// module's by its module type.
ContentSecurityPolicy::RequestContext RequestContextOf(
    const FetchParameters& params) {
  using RequestContext = ContentSecurityPolicy::RequestContext;
  switch (params.type) {
    case ResourceType::kImage:
      if (params.image_set) {
        return RequestContext::kImageSet;
      }
      if (params.plugin_destination) {
        return RequestContextOf(*params.plugin_destination);
      }
      return RequestContext::kImage;
    // SVGResourceDocumentContent::Fetch() sets an image's.
    case ResourceType::kSVGDocument:
      return RequestContext::kImage;
    case ResourceType::kCSSStyleSheet:
      return RequestContext::kStyle;
    case ResourceType::kScript:
      switch (params.module_destination.value_or(FetchDestination::kScript)) {
        case FetchDestination::kJson:
          return RequestContext::kJson;
        case FetchDestination::kStyle:
          return RequestContext::kStyle;
        case FetchDestination::kText:
          return RequestContext::kText;
        case FetchDestination::kWorker:
          return RequestContext::kWorker;
        default:
          return RequestContext::kScript;
      }
    case ResourceType::kFont:
      return RequestContext::kFont;
    case ResourceType::kRaw:
      return RequestContext::kFetch;
    case ResourceType::kLinkPrefetch:
      return RequestContext::kPrefetch;
    case ResourceType::kXSLStyleSheet:
      return RequestContext::kXslt;
    case ResourceType::kTextTrack:
      return RequestContext::kTrack;
  }
  NOTREACHED();
}

// MemoryCache::RemoveFragmentIdentifierIfNeeded(): an HTTP URL's resource is
// the same whatever its fragment, but a data: or a blob: URL's is its own for
// each.
GURL WithoutFragment(const GURL& url) {
  if (!url.has_ref() || !url.SchemeIsHTTPOrHTTPS()) {
    return url;
  }
  GURL::Replacements no_fragment;
  no_fragment.ClearRef();
  return url.ReplaceComponents(no_fragment);
}

// The spec of WithoutFragment(url), as a view of url's own, so that comparing
// copies nothing, not even a long data: URL.
std::string_view CacheKeyOf(const GURL& url) {
  const std::string_view spec = url.possibly_invalid_spec();
  if (!url.has_ref() || !url.SchemeIsHTTPOrHTTPS()) {
    return spec;
  }
  // The fragment starts after its '#'.
  return spec.substr(
      0, static_cast<size_t>(url.parsed_for_possibly_invalid_spec().ref.begin) -
             1);
}

FetchDestination DestinationOf(ResourceType type) {
  switch (type) {
    case ResourceType::kImage:
    case ResourceType::kSVGDocument:
      return FetchDestination::kImage;
    case ResourceType::kCSSStyleSheet:
      return FetchDestination::kStyle;
    case ResourceType::kScript:
      return FetchDestination::kScript;
    case ResourceType::kFont:
      return FetchDestination::kFont;
    case ResourceType::kRaw:
      return FetchDestination::kEmpty;
    case ResourceType::kLinkPrefetch:
      return FetchDestination::kPrefetch;
    case ResourceType::kXSLStyleSheet:
      return FetchDestination::kXslt;
    case ResourceType::kTextTrack:
      return FetchDestination::kTrack;
  }
}

// The mode and credentials mode of a request of `type`'s Request Kind that
// names none: @font-face's for a font, fetch()'s for a raw request, the
// kind's own for an XSLT style sheet, which only goes in mode same-origin,
// and an image's for an SVG document, whose mode same-origin goes with it.
std::pair<FetchMode, FetchCredentialsMode> KindModes(ResourceType type) {
  switch (type) {
    case ResourceType::kImage:
    case ResourceType::kSVGDocument:
    case ResourceType::kCSSStyleSheet:
    case ResourceType::kScript:
    case ResourceType::kLinkPrefetch:
    case ResourceType::kTextTrack:
      return {FetchMode::kNoCors, FetchCredentialsMode::kInclude};
    case ResourceType::kFont:
    case ResourceType::kRaw:
      return {FetchMode::kCors, FetchCredentialsMode::kSameOrigin};
    case ResourceType::kXSLStyleSheet:
      return {FetchMode::kSameOrigin, FetchCredentialsMode::kInclude};
  }
}

// Resource::IsLoadEventBlockingResourceType(): a script holds the load event
// back through its element instead.
bool IsLoadEventBlockingResourceType(ResourceType type) {
  switch (type) {
    case ResourceType::kImage:
    case ResourceType::kCSSStyleSheet:
    case ResourceType::kFont:
    case ResourceType::kXSLStyleSheet:
    case ResourceType::kSVGDocument:
      return true;
    case ResourceType::kScript:
    case ResourceType::kRaw:
    case ResourceType::kLinkPrefetch:
    case ResourceType::kTextTrack:
      return false;
  }
}

// Whether `feature` is on for the Page, or on, its setting for stable, with
// no isolate that has the bindings' data.
bool IsStableFeatureEnabled(bindings::RuntimeFeature feature) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return !features || features->IsEnabled(feature);
}

}  // namespace

// What a resource's fetch hears, which keeps the resource until it ends.
class ResourceFetcher::ResourceLoader final : public FetchClient {
 public:
  ResourceLoader(Resource& resource,
                 ResourceFetcher& fetcher,
                 ResourceLoadScheduler::ClientId scheduler_client_id)
      : resource_(&resource),
        fetcher_(&fetcher),
        scheduler_client_id_(scheduler_client_id) {}

  ResourceLoader(const ResourceLoader&) = delete;
  ResourceLoader& operator=(const ResourceLoader&) = delete;

  ~ResourceLoader() override = default;

  // FetchClient:
  void OnStarted(FetchController& controller) override {
    controller_ = &controller;
  }
  void OnResponseStarted(const FetchResponseHead& head) override {
    std::string mime_type =
        GetMimeTypeAndCharset(HeaderField(head.headers, "content-type"))
            .mime_type;
    // ResourceLoader::CheckResponseNosniff(): a style request's response
    // that says nosniff fails unless it is text/css, with Chrome's console
    // error.
    if (resource_->GetType() == ResourceType::kCSSStyleSheet &&
        IsContentTypeOptionsNosniff(head.headers) &&
        !base::EqualsCaseInsensitiveASCII(mime_type, "text/css")) {
      FailNosniffStyle(head, mime_type);
      return;
    }
    resource_->ResponseReceived(head, std::move(mime_type));
    // ResourceLoader::DidReceiveResponseInternal(): a status of 400 or more
    // fails a resource that does not ignore it, as the response reaches
    // Blink, which is now unless a background processor holds it, and the
    // entry counts none of the body, whose length Blink's response then never
    // gets.
    if (resource_->StatusFailsLoad()) {
      controller_->CountNoBodyInEntry();
      if (!resource_->ProcessorHoldsResponse()) {
        Fail(kHttpResponseCodeFailure);
      }
    }
  }
  bool IsUnusedPreload() const override { return resource_->IsUnusedPreload(); }
  void OnStaleRevalidator(StaleRevalidator revalidator) override {
    // The resource keeps it for a later request that takes it once stale,
    // even while it still loads.
    resource_->SetStaleRevalidator(std::move(revalidator));
  }
  void OnStaleRevalidationRequested() override {
    // HandleLoaderFinish() sends it now only if the network asked, not by how
    // fresh the response is by now, which a response of max-age=0 never is.
    // A status of 400 or more that the resource does not ignore never gets
    // there: ResourceLoader::DidReceiveResponse() fails the load, whose
    // HandleLoaderError() sends none, also once a streamed script's response
    // reaches Blink with all of its body.
    if (resource_->StatusFailsLoad()) {
      return;
    }
    if (ResourceFetcher* const fetcher = fetcher_.Get()) {
      fetcher->ScheduleStaleRevalidate(*resource_);
    }
  }
  void OnResponseBody(std::string bytes) override {
    if (!resource_->AppendDataFromLoader(bytes)) {
      FinishAsDecodeError();
      return;
    }
    // A resource's body is taken as it comes.
    controller_->TookBody(bytes.size());
    // The streamer lets the response go to Blink once the start of the body
    // shows an encoding that V8 does not stream, and Blink fails it then.
    if (resource_->StatusFailsLoad() && !resource_->ProcessorHoldsResponse()) {
      Fail(kHttpResponseCodeFailure);
    }
  }
  void OnResponseEnded(int net_error) override {
    resource_->SetCancelLoad(base::OnceClosure());
    resource_->Finish(net_error);
    if (ResourceFetcher* const fetcher = fetcher_.Get()) {
      fetcher->LoadFinished(*resource_);
      // DidFinishLoading() and DidFail(): the next fetch that waits starts.
      fetcher->scheduler_.Release(scheduler_client_id_, /*schedule=*/true);
    }
  }

  void OnRedirect(const GURL& new_url) override {
    if (ResourceFetcher* const fetcher = fetcher_.Get()) {
      fetcher->DidRedirect(*resource_, new_url);
    }
  }

  // Ends the fetch, and destroys this before it returns, then lets the next
  // fetch that waits start.
  void Cancel() {
    const cppgc::WeakPersistent<ResourceFetcher> fetcher = fetcher_;
    const ResourceLoadScheduler::ClientId id = scheduler_client_id_;
    controller_->Cancel();
    if (fetcher) {
      fetcher->scheduler_.Release(id, /*schedule=*/true);
    }
  }

  // The network service hears of it once the fetch runs, and the scheduler
  // while it waits. Blink's request is made before that wait, so that it may
  // start sooner then, but with its first priority.
  void DidChangePriority(FetchPriority priority) {
    ResourceFetcher* const fetcher = fetcher_.Get();
    if (!fetcher) {
      return;
    }
    if (!fetcher->scheduler_.IsRunning(scheduler_client_id_)) {
      fetcher->scheduler_.SetPriority(scheduler_client_id_, priority);
    } else if (controller_) {
      controller_->RaisePriority(priority);
    }
  }

  base::WeakPtr<ResourceLoader> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }
  ResourceLoadScheduler::ClientId scheduler_client_id() const {
    return scheduler_client_id_;
  }

 private:
  // A response that the check blocked: the console's error, then the load
  // fails as ResourceError::CancelledDueToAccessCheckError(), ERR_ABORTED.
  void FailNosniffStyle(const FetchResponseHead& head,
                        const std::string& mime_type) {
    if (ResourceFetcher* const fetcher = fetcher_.Get()) {
      Document* const document = fetcher->document_.Get();
      if (Window* const window = document ? document->DefaultView() : nullptr) {
        window->AddConsoleMessage(
            ConsoleLevel::kError,
            "Refused to apply style from '" + head.url +
                "' because its MIME type ('" + mime_type +
                "') is not a supported stylesheet MIME type, and strict MIME "
                "checking is enabled.");
      }
    }
    Fail(kAborted);
  }

  // ImageResource::DecodeError() of an image whose body no decoder takes,
  // under OnResponseBody(): AbortResponseBodyLoading(), then
  // DidFinishLoading() with what had come, whose loader goes, and the next
  // fetch that waits starts, before the resource ends as a decode error.
  void FinishAsDecodeError() {
    const cppgc::Persistent<Resource> resource = resource_;
    ResourceFetcher* const fetcher = fetcher_.Get();
    const ResourceLoadScheduler::ClientId id = scheduler_client_id_;
    resource->SetCancelLoad(base::OnceClosure());
    controller_->FinishAndCancel();
    if (fetcher) {
      fetcher->scheduler_.Release(id, /*schedule=*/true);
    }
    resource->FinishAsDecodeError();
    if (fetcher) {
      fetcher->LoadFinished(*resource);
    }
  }

  // HandleError(), under a call to this from the fetch: the request ends,
  // which destroys this once that call has returned, before the body that is
  // still to come, and the resource fails with `net_error`.
  void Fail(int net_error) {
    const cppgc::Persistent<Resource> resource = resource_;
    ResourceFetcher* const fetcher = fetcher_.Get();
    resource->SetCancelLoad(base::OnceClosure());
    Cancel();
    resource->Finish(net_error);
    if (fetcher) {
      fetcher->LoadFinished(*resource);
    }
  }

  const cppgc::Persistent<Resource> resource_;
  const cppgc::WeakPersistent<ResourceFetcher> fetcher_;
  const ResourceLoadScheduler::ClientId scheduler_client_id_;
  raw_ptr<FetchController> controller_ = nullptr;
  base::WeakPtrFactory<ResourceLoader> weak_factory_{this};
};

std::optional<ResourceType> ResourceTypeFromAsAttribute(
    std::u16string_view as) {
  if (as == u"image") {
    return ResourceType::kImage;
  }
  if (as == u"script") {
    return ResourceType::kScript;
  }
  if (as == u"style") {
    return ResourceType::kCSSStyleSheet;
  }
  if (as == u"font") {
    return ResourceType::kFont;
  }
  if (as == u"fetch") {
    return ResourceType::kRaw;
  }
  if (as == u"track") {
    return ResourceType::kTextTrack;
  }
  return std::nullopt;
}

FetchParameters::FetchParameters() = default;
FetchParameters::FetchParameters(const FetchParameters&) = default;
FetchParameters& FetchParameters::operator=(const FetchParameters&) = default;
FetchParameters::~FetchParameters() = default;

ResourceFetcher::ResourceFetcher(Document& document) : document_(&document) {}

ResourceFetcher::~ResourceFetcher() = default;

void ResourceFetcher::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(resources_);
  visitor->Trace(blocking_);
  visitor->Trace(not_loaded_images_);
}

Resource* ResourceFetcher::CachedResource(const GURL& url,
                                          ResourceType type) const {
  const std::string_view key = CacheKeyOf(url);
  const bool svg_document = type == ResourceType::kSVGDocument;
  for (size_t i = resources_.size(); i > 0; --i) {
    Resource* const resource = resources_[i - 1];
    if (CacheKeyOf(resource->Url()) == key && resource->InMemoryCache() &&
        (resource->GetType() == ResourceType::kSVGDocument) == svg_document &&
        !IsRevokedBlob(*resource)) {
      return resource;
    }
  }
  return nullptr;
}

bool ResourceFetcher::IsInMemoryCache(const Resource& resource) const {
  return CachedResource(resource.Url(), resource.GetType()) == &resource;
}

// static
bool ResourceFetcher::IsRevokedBlob(const Resource& resource) {
  // A blob: URL that a context revoked, which Blink's revokeObjectURL()
  // drops from the memory cache that every document of the renderer shares,
  // even from another partition, where the browser keeps the blob: only a
  // preload, which Blink keeps apart, still has it.
  if (!resource.Url().SchemeIsBlob() || resource.IsUnusedPreload()) {
    return false;
  }
  const std::optional<BlobUrlRegistry::Entry> entry =
      BlobUrlRegistry::Get().ResolveEntry(resource.Url());
  return !entry ||
         entry->revokes_from_other_partitions != resource.BlobUrlRevokes();
}

void ResourceFetcher::RemoveUrlFromCache(const GURL& url) {
  const GURL key = WithoutFragment(url);
  resources_.EraseIf([&key](Resource* resource) {
    return !resource->IsUnusedPreload() &&
           WithoutFragment(resource->Url()) == key;
  });
}

void ResourceFetcher::ClearSpeculativeMarkupPreloads() {
  const auto speculative = [](const Resource* resource) {
    return resource->IsUnusedPreload() && !resource->IsLinkPreload();
  };
  // GetSVGCacheIdentifier() gives SVG documents a memory cache of their own,
  // which holds no preload.
  const auto apart = [](const Resource* resource) {
    return resource->GetType() == ResourceType::kSVGDocument;
  };
  // Blink's memory cache keeps one resource of a URL, which took the place of
  // those before it, so a preload that goes as the newest of its URL leaves
  // none of them in it. The others go too, but for a link preload, which
  // Blink keeps apart for the one request that takes it. `gone` ends with the
  // URLs whose newest resource is such a preload, as views of their URLs,
  // which no garbage collection takes while this runs.
  std::set<std::string_view> gone;
  bool any = false;
  for (size_t i = 0; i < resources_.size(); ++i) {
    const Resource* const resource = resources_[i];
    if (apart(resource)) {
      continue;
    }
    if (speculative(resource)) {
      any = true;
      gone.insert(CacheKeyOf(resource->Url()));
    } else if (!gone.empty()) {
      gone.erase(CacheKeyOf(resource->Url()));
    }
  }
  if (!any) {
    return;
  }
  resources_.EraseIf([&gone, &speculative, &apart](Resource* resource) {
    if (apart(resource)) {
      return false;
    }
    if (speculative(resource)) {
      return true;
    }
    if (!gone.contains(CacheKeyOf(resource->Url()))) {
      return false;
    }
    if (resource->IsUnusedPreload()) {
      resource->RemoveFromMemoryCache();
      return false;
    }
    return true;
  });
}

Resource* ResourceFetcher::UnusedPreload(const GURL& url,
                                         ResourceType type) const {
  const GURL key = WithoutFragment(url);
  for (size_t i = resources_.size(); i > 0; --i) {
    Resource* const resource = resources_[i - 1];
    if (resource->IsUnusedPreload() && resource->GetType() == type &&
        WithoutFragment(resource->Url()) == key) {
      return resource;
    }
  }
  return nullptr;
}

Resource* ResourceFetcher::MatchPreload(const FetchParameters& params) {
  Resource* const resource = UnusedPreload(params.url, params.type);
  if (!resource) {
    return nullptr;
  }
  if (!params.integrity.empty() &&
      !IntegritySetsEqual(resource->Integrity(), params.integrity)) {
    return nullptr;
  }
  if (resource->Mode() != params.mode ||
      resource->Credentials() != params.credentials ||
      resource->SkipsServiceWorker() != params.skip_service_worker) {
    return nullptr;
  }
  resource->SetIsUnusedPreload(false);
  if (resource->HttpStatus() == 304) {
    return nullptr;
  }
  // RevalidationPolicy::kUse, as for any request that a preload answers.
  if (resource->ShouldRevalidateStaleResponse()) {
    ScheduleStaleRevalidate(*resource);
  }
  return resource;
}

bool ResourceFetcher::IsLastAsked(const Resource& resource) const {
  // Only a resource asked for since can take its place, so the URLs of the
  // others need no look.
  std::optional<GURL> key;
  for (size_t i = 0; i < resources_.size(); ++i) {
    const Resource* const other = resources_[i];
    if (other->LastAsked() <= resource.LastAsked()) {
      continue;
    }
    if (!key) {
      key = WithoutFragment(resource.Url());
    }
    if (WithoutFragment(other->Url()) == *key) {
      return false;
    }
  }
  return true;
}

bool ResourceFetcher::CanUse(const Resource& existing,
                             const FetchParameters& params) const {
  // MustRefetchDueToIntegrityMetadata(): a request with integrity metadata
  // takes only a resource fetched with the same.
  if (!params.integrity.empty() &&
      !IntegritySetsEqual(existing.Integrity(), params.integrity)) {
    return false;
  }
  if (existing.GetType() != params.type) {
    return false;
  }
  // A data: URL's resource is static, also one that failed.
  if (existing.Url().SchemeIs(url::kDataScheme)) {
    return true;
  }
  if (IsRevokedBlob(existing)) {
    return false;
  }
  // Resource::CanReuse(): the same mode and credentials mode, which
  // MatchPreload() does not ask of a link preload or of the scanner's own
  // request that takes an unused preload of the URL and type, as a link of
  // both preload and modulepreload takes the scanner's module request.
  const bool preload_takes_preload =
      existing.IsUnusedPreload() &&
      (params.is_link_preload || params.speculative_preload_type !=
                                     SpeculativePreloadType::kNotSpeculative);
  if (!preload_takes_preload &&
      (existing.Mode() != params.mode ||
       existing.Credentials() != params.credentials ||
       existing.SkipsServiceWorker() != params.skip_service_worker)) {
    return false;
  }
  // A load that failed, by a network error or by an error status of a type
  // that does not ignore it, left Blink's memory cache, as
  // Resource::FinishAsError() removes it, so only a request that matches it
  // as a preload takes it.
  if (existing.LoadFailed() && !existing.IsUnusedPreload()) {
    return false;
  }
  if (params.type != ResourceType::kRaw) {
    // During the initial load, one request for a URL, even for an image that
    // did not decode, as one of an error status does not.
    const Document* const document = document_.Get();
    if (document && !document->LoadEventFinished()) {
      return true;
    }
    // One that did not start yet has no response that could be stale.
    if (existing.IsLoading() || existing.StillNeedsLoad()) {
      return true;
    }
  }
  // MatchPreload() hands over an unused link preload whatever came of it, so
  // a request takes one that failed as it takes one that loaded. The
  // scanner's own preloads are gone once parsing ends
  // (ClearSpeculativeMarkupPreloads()).
  if (existing.ErrorOccurred() &&
      !(existing.IsUnusedPreload() && existing.IsLinkPreload())) {
    return false;
  }
  // An image is reused without cache validation, even with no-store, as
  // kReuseNoStoreImageOnSameSrcReassignment has it, while the document has
  // asked for nothing else at its URL since: Blink's cached_resources_map_
  // keeps the last resource of each URL, of any type, an SVG document's too,
  // which the memory cache keeps apart. The cache's rules decide for any
  // other, which the Session's cache answers.
  if (existing.GetType() == ResourceType::kImage && IsLastAsked(existing)) {
    return true;
  }
  // An unused preload is the one a request matches, as MatchPreload() takes
  // it. What the HTTP cache allows of any other is the Session's: a Known
  // Gap for no-store and validation in the memory cache.
  return existing.IsUnusedPreload();
}

Resource* ResourceFetcher::RequestResource(const FetchParameters& params) {
  Document* const document = document_.Get();
  Window* const window = document ? document->DefaultView() : nullptr;
  if (!window || !params.url.is_valid()) {
    return nullptr;
  }
  // FetchParameters::SetCrossOriginAccessControl() takes a user and a password
  // off the URL of a request of mode cors.
  if (params.mode == FetchMode::kCors && HasUserInfo(params.url)) {
    FetchParameters without_user_info = params;
    without_user_info.url = WithoutUserInfo(params.url);
    return RequestResource(without_user_info);
  }
  // PrepareResourceRequestForCacheAccess() holds it to the report-only
  // policies first, which a speculative preload reports nothing to, as the
  // element that takes it reports for both.
  const ContentSecurityPolicy::RequestContext request_context =
      RequestContextOf(params);
  const RequestCSPOptions csp_options{
      .nonce = params.nonce,
      .integrity_metadata = &params.integrity,
      .parser_disposition = params.parser_disposition,
      .reporting = params.speculative_preload_type ==
                           SpeculativePreloadType::kNotSpeculative
                       ? ContentSecurityPolicy::ReportingDisposition::kReport
                       : ContentSecurityPolicy::ReportingDisposition::
                             kSuppressReporting};
  // A prefetch has no request context yet, as LinkPrefetchResource::Fetch()
  // names none, so no report-only policy holds it, and Chrome upgrades none
  // of itself, though upgrade-insecure-requests upgrades it.
  if (params.type != ResourceType::kLinkPrefetch) {
    // Both PrepareResourceRequest() and CanRequest() ask of an HTTP URL
    // without its fragment, as MemoryCache::RemoveFragmentIdentifierIfNeeded()
    // leaves it, which their console messages show, though the entry of a
    // request that they block keeps it.
    window->CheckCSPForRequest(request_context, WithoutFragment(params.url),
                               csp_options);
  }
  // PopulateResourceRequestBeforeCacheAccess(): the upgrade, which the rest
  // of the request, its resource too, takes. Only a request that goes to the
  // Session has redirects to upgrade, so a URL that the Page answers itself,
  // such as a data: URL, which may be large, is neither copied nor changed.
  if (params.url.SchemeIsHTTPOrHTTPS()) {
    GURL url = params.url;
    if (MixedContentChecker::UpgradeInsecureRequest(*window, request_context,
                                                    url)) {
      FetchParameters upgraded = params;
      upgraded.url = std::move(url);
      upgraded.upgrade_if_insecure = true;
      return RequestUpgradedResource(upgraded, request_context, csp_options);
    }
  }
  return RequestUpgradedResource(params, request_context, csp_options);
}

Resource* ResourceFetcher::RequestUpgradedResource(
    const FetchParameters& params,
    ContentSecurityPolicy::RequestContext request_context,
    const RequestCSPOptions& csp_options) {
  Document* const document = document_.Get();
  Window* const window = document->DefaultView();
  const GURL checked_url = WithoutFragment(params.url);
  // PrepareRequest() blocks what FrameFetchContext::CanRequest() refuses, even
  // for a preload, with ResourceForBlockedRequest(), and its entry: a request
  // in mode same-origin of another origin, but for a data: URL and one that
  // the document may not show, which CanRequest() refuses first, the enforced
  // policies' refusal, a use element's data: URL, as RemoveDataUrlInSvgUse
  // has it, both of those with Chrome's console error of an access check, a
  // URL with a user or a password, mixed content, and last a URL that may be
  // dangling markup.
  // CanRequest() refuses a URL that the document may not show before it asks
  // the enforced policies, as SecurityOrigin::CanDisplay() refuses it, whose
  // direct-launch scheme holds navigations alone, so the policies report
  // nothing of one, which goes on as before.
  const bool data_url = params.url.SchemeIs(url::kDataScheme);
  const bool displayable =
      CanDisplaySubresource(window->GetSecurityOrigin(), params.url);
  if (document->RefusesRequestWhileFreezing(params.url) ||
      (params.mode == FetchMode::kSameOrigin && !data_url && displayable &&
       !CanRequestInModeSameOrigin(*window, checked_url)) ||
      (displayable && !window->AllowedByEnforcedCSP(
                          request_context, checked_url, csp_options)) ||
      (data_url && params.initiator_name == u"use" &&
       IsStableFeatureEnabled(
           bindings::RuntimeFeature::kRemoveDataUrlInSvgUse) &&
       !CanRequestInModeSameOrigin(*window, checked_url)) ||
      window->BlocksCredentialedSubresource(params.url) ||
      (displayable && MixedContentChecker::ShouldBlockFetch(
                          *window, request_context, checked_url, checked_url,
                          csp_options.reporting)) ||
      ExecutionContext::BlocksDanglingMarkup(params.url)) {
    Resource* const blocked = bindings::MakeGarbageCollected<Resource>(
        params.type, params.url, params.mode, params.credentials);
    blocked->Block();
    // PopulateAndAddResourceTimingInfo().
    if (!params.from_origin_dirty_style_sheet) {
      window->AddBlockedResourceTiming(
          params.url,
          // A script names none, whose entry's is "script".
          params.initiator_name.empty() ? u"script" : params.initiator_name,
          params.render_blocking);
    }
    return blocked;
  }
  // GetDeferPolicy(): a font loads once text uses it, unless a link preloads
  // it.
  const bool is_deferred =
      (params.type == ResourceType::kFont && !params.is_link_preload) ||
      params.defer_image_load;
  // MatchPreload() first: an unused preload of the URL and type, which a
  // newer resource of the URL and another type does not hide, and then the
  // newest resource of the URL, as Blink's memory cache keeps one.
  Resource* existing = UnusedPreload(params.url, params.type);
  if (!existing || !CanUse(*existing, params)) {
    existing = CachedResource(params.url, params.type);
  }
  if (existing && CanUse(*existing, params)) {
    if (existing->IsUnusedPreload() && !params.is_link_preload) {
      // A speculative preload takes it and leaves it unused, as
      // MatchPreload() returns it before it marks it.
      if (params.speculative_preload_type ==
          SpeculativePreloadType::kNotSpeculative) {
        existing->SetIsUnusedPreload(false);
      }
      if (existing->IsLinkPreload()) {
        MakePreloadedResourceBlockIfNeeded(*existing, params);
      }
    } else if (existing->IsUnusedPreload() && params.is_link_preload &&
               params.speculative_preload_type ==
                   SpeculativePreloadType::kNotSpeculative) {
      // MatchPreload(): a link preload that takes a speculative one makes it a
      // link preload's, whose integrity result each element honours, but not
      // the scanner's own request for a link, which it returns first.
      existing->SetIsLinkPreload(true);
    }
    // RevalidationPolicy::kUse: a resource whose response has gone stale,
    // though stale-while-revalidate lets it be used, is revalidated. A load
    // that a status of 400 or more failed is loaded again, but a preload that
    // failed so stays one that a request takes, and revalidates.
    if (existing->ShouldRevalidateStaleResponse()) {
      ScheduleStaleRevalidate(*existing);
    }
    // A request of a higher priority raises that of a load that it takes, as an
    // image's of a preload. Blink raises that of every type.
    const FetchPriority priority = ComputeLoadPriority(params);
    if (params.type == ResourceType::kImage &&
        priority > existing->Priority()) {
      existing->DidChangePriority(priority);
    }
    existing->SetLastAsked(++asks_);
    // ResourceNeedsLoad().
    if (!is_deferred && existing->StillNeedsLoad()) {
      existing->StartLoadIfNeeded(params.load_blocking);
      if (data_url && params.type == ResourceType::kImage) {
        LoadWaitingDataImages(*document, params.url);
      }
    }
    return existing;
  }
  Resource* const resource = bindings::MakeGarbageCollected<Resource>(
      params.type, params.url, params.mode, params.credentials);
  resource->SetIntegrity(params.integrity);
  resource->SetCharset(params.charset);
  // ResourceFetcher::PrepareRequest(): one that leaves its referrer policy to
  // the document goes with the document's.
  resource->SetReferrerPolicy(params.referrer_policy ==
                                      FetchReferrerPolicy::kDefault
                                  ? document->GetReferrerPolicy()
                                  : params.referrer_policy);
  resource->SetIsUnusedPreload(params.is_link_preload ||
                               params.speculative_preload_type !=
                                   SpeculativePreloadType::kNotSpeculative);
  resource->SetIsLinkPreload(params.is_link_preload);
  resource->SetSkipsServiceWorker(params.skip_service_worker);
  resource->SetLastAsked(++asks_);
  resource->SetFetcher(this);
  // The memory cache let a revoked blob: URL's resources go, so a new one of
  // the URL, which a revoke from another partition lets load again, does not
  // keep them.
  if (params.url.SchemeIsBlob()) {
    resources_.EraseIf([](Resource* cached) { return IsRevokedBlob(*cached); });
  }
  // A font of the URL that has loaded is of no more use, as the new one hides
  // it from every request. The faces that have it keep it themselves.
  if (params.type == ResourceType::kFont) {
    resources_.EraseIf([key = WithoutFragment(params.url)](Resource* cached) {
      return cached->GetType() == ResourceType::kFont && cached->IsLoaded() &&
             !cached->IsUnusedPreload() && !cached->HasClients() &&
             WithoutFragment(cached->Url()) == key;
    });
  }
  // Nor is an image that no element waits with any more, which Blink's weak map
  // of the resources lets go.
  if (params.defer_image_load) {
    resources_.EraseIf([](Resource* cached) {
      return cached->GetType() == ResourceType::kImage &&
             cached->StillNeedsLoad() && !cached->HasClients();
    });
  }
  resources_.push_back(resource);
  if (is_deferred) {
    if (data_url && params.type == ResourceType::kImage) {
      DataImageWillWait(*document, *resource);
    }
    FetchRequestData request = MakeRequest(*resource, params);
    // PrepareResourceRequest() names the referrer now, which a script may
    // change until the load begins.
    if (request.referrer == kClientReferrer) {
      request.referrer = document->OutgoingReferrer();
    }
    const FetchPriority kind_priority = TypeToPriority(params.type);
    resource->SetPriority(request.priority.value_or(kind_priority),
                          params.priority_hint);
    resource->DeferLoad(base::BindOnce(
        [](FetchParameters params, FetchRequestData request,
           ResourceFetcher& fetcher, Resource& resource, bool load_blocking) {
          params.load_blocking = load_blocking;
          // The request that starts it may have raised it.
          request.priority.reset();
          if (resource.Priority() != TypeToPriority(params.type)) {
            request.priority = resource.Priority();
          }
          fetcher.StartLoad(resource, params, std::move(request));
        },
        params, std::move(request)));
  } else if (params.url.SchemeIs(url::kDataScheme)) {
    // CreateResourceForStaticData(): parsed and loaded now, with no
    // request. One that does not parse fails, as its loader would.
    std::optional<DataUrlResponse> data = ParseDataUrl(params.url);
    const bool is_static = data && IsSupportedMimeType(data->mime_type);
    if (data) {
      FetchResponseHead head;
      head.status = 200;
      head.status_text = "OK";
      head.url = params.url.spec();
      head.headers = "Content-Type: " + data->content_type + "\n";
      resource->ResponseReceived(std::move(head), std::move(data->mime_type));
      resource->AppendData(data->body);
    }
    resource->Finish(data ? 0 : kInvalidUrl);
    if (params.type == ResourceType::kImage) {
      // One that is no image enters the memory cache after it has failed, and
      // stays there. But one that a loader fails leaves it: one without data
      // or of a type that Blink doesn't know, and the one that waited for its
      // place, which Blink takes here.
      const bool had_waited = LoadWaitingDataImages(*document, params.url);
      if (resource->ErrorOccurred() && (had_waited || !is_static)) {
        RemoveFromMemoryCache(*resource);
      }
    }
  } else {
    StartLoad(*resource, params, MakeRequest(*resource, params));
  }
  return resource;
}

FetchRequestData ResourceFetcher::MakeRequest(const Resource& resource,
                                              const FetchParameters& params) {
  FetchRequestData request;
  // The Page answers a data: URL, which may be large, from the resource's own.
  if (params.url.SchemeIs(url::kDataScheme)) {
    return request;
  }
  request.method = "GET";
  request.url = params.url.spec();
  if (params.module_destination) {
    // A module's request says its modes, as one always has.
    request.destination = *params.module_destination;
    request.is_module = true;
    request.mode = params.mode;
    request.credentials = params.credentials;
  } else {
    request.destination =
        params.plugin_destination.value_or(DestinationOf(params.type));
    // Only a link's preload as fetch, the element's or the preload
    // scanner's, asks for a raw resource here, whose request context
    // DetermineRequestContext() makes SUBRESOURCE.
    request.is_link_preload = params.type == ResourceType::kRaw;
    // Its modes go only where they are not its kind's own.
    const auto [kind_mode, kind_credentials] = KindModes(params.type);
    if (params.mode != kind_mode) {
      request.mode = params.mode;
    }
    if (params.credentials != kind_credentials) {
      request.credentials = params.credentials;
    }
  }
  request.referrer_policy = resource.ReferrerPolicy();
  const FetchPriority priority = ComputeLoadPriority(params);
  if (priority != TypeToPriority(params.type)) {
    request.priority = priority;
  }
  request.referrer = params.referrer;
  // SetFetchIntegrity(), or the preload scanner's SetExpectedPublicKeys().
  request.expected_public_keys = ExpectedPublicKeysOf(params.integrity);
  request.render_blocking = params.render_blocking;
  request.initiator_type = params.initiator_name;
  request.no_resource_timing = params.from_origin_dirty_style_sheet;
  request.use_stream_on_response = params.use_stream_on_response;
  // What its redirects are held to, as its first URL was.
  request.csp_nonce = params.nonce;
  request.csp_integrity = params.integrity;
  request.csp_parser_disposition = params.parser_disposition;
  request.image_set = params.image_set;
  request.upgrade_if_insecure = params.upgrade_if_insecure;
  // PrepareResourceRequestForCacheAccess(): the cache mode that the frame
  // gives it as it is asked for, which it keeps while the scheduler queues
  // it, past the load event too.
  if (const Fetcher* const fetcher = document_->DefaultView()->GetFetcher()) {
    fetcher->TakeFrameCacheMode(request);
  }
  return request;
}

void ResourceFetcher::StartLoad(Resource& resource,
                                const FetchParameters& params,
                                FetchRequestData request) {
  if (!document_->DefaultView()->GetFetcher() && !params.url.SchemeIsBlob() &&
      !params.url.SchemeIs(url::kDataScheme)) {
    // A window with no Session to fetch through.
    resource.Finish(kInvalidUrl);
    return;
  }
  // A fetch of a type that blocks the load event holds it back, unless it is
  // a link preload or nothing lets it go.
  if (IsLoadEventBlockingResourceType(params.type) && params.load_blocking &&
      !params.is_link_preload) {
    blocking_.push_back(&resource);
    document_->IncrementLoadEventDelayCount();
  }
  // ResourceLoader::Start(): the fetch waits for the scheduler, unless its
  // URL is not HTTP or HTTPS. One cancelled while it waits never starts.
  const ResourceLoadScheduler::ClientId id = scheduler_.GenerateClientId();
  auto loader = std::make_unique<ResourceLoader>(resource, *this, id);
  resource.SetCancelLoad(base::BindOnce(
      [](const cppgc::WeakPersistent<ResourceFetcher>& self,
         ResourceLoadScheduler::ClientId id) {
        if (self) {
          self->scheduler_.Release(id, /*schedule=*/true);
        }
      },
      cppgc::WeakPersistent<ResourceFetcher>(this), id));
  // A blob: URL names the blob that it names when the load is asked for, as
  // Blink resolves it then.
  std::optional<BlobUrlRegistry::Entry> blob;
  if (params.url.SchemeIsBlob()) {
    if (const std::optional<BlobUrlRegistry::Entry> entry =
            BlobUrlRegistry::Get().ResolveEntry(params.url)) {
      resource.SetBlobUrlRevokes(entry->revokes_from_other_partitions);
    }
    blob = PublicUrlManager::Resolve(*document_->DefaultView(), params.url);
  }
  const FetchPriority priority =
      request.priority.value_or(TypeToPriority(params.type));
  resource.SetPriority(priority, params.priority_hint);
  resource.SetPriorityCallback(base::BindRepeating(
      &ResourceLoader::DidChangePriority, loader->GetWeakPtr()));
  if (params.type == ResourceType::kImage) {
    not_loaded_images_.PushBackInPlaceOfGone(&resource);
    if (CanRaiseImage(resource)) {
      document_->RequestLayoutInFrame(LayoutReason::kLoadingImages);
    }
  }
  const base::AutoReset<std::optional<ResourceLoadScheduler::ClientId>>
      starting(&starting_load_, id);
  scheduler_.Request(
      id,
      base::BindOnce(
          [](const cppgc::WeakPersistent<ResourceFetcher>& self,
             ResourceLoadScheduler::ClientId id,
             const cppgc::Persistent<Resource>& resource,
             FetchRequestData request,
             std::optional<BlobUrlRegistry::Entry> blob,
             std::unique_ptr<ResourceLoader> loader) {
            if (self) {
              self->RunLoad(*resource, std::move(request), std::move(blob),
                            std::move(loader),
                            /*queued=*/self->starting_load_ != id);
            }
          },
          cppgc::WeakPersistent<ResourceFetcher>(this), id,
          cppgc::Persistent<Resource>(&resource), std::move(request),
          std::move(blob), std::move(loader)),
      params.url.SchemeIsHTTPOrHTTPS()
          ? ResourceLoadScheduler::ThrottleOption::kThrottleable
          : ResourceLoadScheduler::ThrottleOption::kCanNotBeStoppedOrThrottled,
      priority);
}

void ResourceFetcher::RunLoad(Resource& resource,
                              FetchRequestData request,
                              std::optional<BlobUrlRegistry::Entry> blob,
                              std::unique_ptr<ResourceLoader> loader,
                              bool queued) {
  Document* const document = document_.Get();
  Window* const window = document ? document->DefaultView() : nullptr;
  if (window && window->HasContext() &&
      resource.Url().SchemeIs(url::kDataScheme)) {
    // ResourceLoader::RequestAsynchronously().
    resource.SetCancelLoad(
        base::BindOnce(&ResourceLoader::Cancel, loader->GetWeakPtr()));
    LocalSchemeFetch::Start(
        LocalSchemeFetch::AnswerDataUrl(resource.Url(), "GET"),
        std::move(loader), *window);
    return;
  }
  const GURL url(request.url);
  // ScriptTypeForStreamingTask(), as ResourceLoader::RequestAsynchronously()
  // makes the streamer's factory: a module's, or a preload's that nothing has
  // taken yet, of a URL whose path ends in .mjs (https://crbug.com/1178198).
  // ResourceFetcher::RequestResource() marks a preload only once StartLoad()
  // returns, so only one whose load the scheduler queued is one by now.
  resource.SetStreamsAsModule(
      request.is_module ||
      (queued && resource.IsUnusedPreload() &&
       base::EndsWith(url.path(), ".mjs",
                      base::CompareCase::INSENSITIVE_ASCII)));
  if (window && window->HasContext() && url.SchemeIsBlob()) {
    // The browser's BlobURLLoader answers it from the blob, with no request,
    // and one of another origin fails, as the browser's partition check
    // fails another storage key's.
    LocalSchemeFetch::Answer answer =
        blob && blob->origin.IsSameOriginWith(window->GetSecurityOrigin())
            ? LocalSchemeFetch::AnswerBlobUrl(url, std::move(blob->blob), "GET",
                                              std::nullopt)
            : LocalSchemeFetch::AnswerRefusedBlobUrl();
    resource.SetCancelLoad(
        base::BindOnce(&ResourceLoader::Cancel, loader->GetWeakPtr()));
    LocalSchemeFetch::Start(std::move(answer), std::move(loader), *window);
    return;
  }
  Fetcher* const fetcher = window ? window->GetFetcher() : nullptr;
  if (!fetcher) {
    // The window lost its Session while the fetch waited.
    resource.SetCancelLoad(base::OnceClosure());
    resource.Finish(kInvalidUrl);
    LoadFinished(resource);
    scheduler_.Release(loader->scheduler_client_id(), /*schedule=*/true);
    return;
  }
  resource.SetCancelLoad(
      base::BindOnce(&ResourceLoader::Cancel, loader->GetWeakPtr()));
  resource.SetRequestedUrl(url);
  fetcher->Fetch(std::move(request), std::move(loader));
}

void ResourceFetcher::DidRedirect(Resource& resource, const GURL& url) {
  resource.SetRequestedUrl(url);
  if (!resource.MissedLayout() || !CanRaiseImage(resource) ||
      !MayShowNewPriority(resource)) {
    return;
  }
  // Chrome's goes on with the priority that it has had since that frame.
  resource.SetMissedLayout(false);
  if (resource.MayShowImage()) {
    document_->UpdateStyleAndLayout();
  }
  document_->RequestLayoutInFrame(LayoutReason::kLoadingImages);
}

void ResourceFetcher::ScheduleCancel(Resource& resource) {
  // ResourceLoader::ScheduleCancel(): a timer of no delay, which cancels the
  // load if still nothing uses it.
  PostTask(base::BindOnce(
      [](const cppgc::WeakPersistent<ResourceFetcher>& fetcher,
         const cppgc::Persistent<Resource>& resource) {
        if (fetcher && resource->IsLoading() && !resource->HasClients()) {
          fetcher->CancelLoad(*resource);
        }
      },
      cppgc::WeakPersistent<ResourceFetcher>(this),
      cppgc::Persistent<Resource>(&resource)));
}

void ResourceFetcher::StopFetching() {
  // CancelLoad() for each that loads, in bulk: each goes from the document's
  // resources and from those that hold the load event back in one pass.
  std::vector<cppgc::Persistent<Resource>> stopped;
  std::vector<base::OnceClosure> cancels;
  for (Resource* const resource : resources_.ToVector()) {
    if (!resource->IsLoading()) {
      continue;
    }
    base::OnceClosure cancel = resource->TakeCancelLoad();
    if (!cancel) {
      continue;
    }
    stopped.emplace_back(resource);
    cancels.push_back(std::move(cancel));
  }
  if (stopped.empty()) {
    return;
  }
  CPPGC_PLUGIN_IGNORE("|stopped| holds them.")
  std::set<const Resource*> going;
  for (const cppgc::Persistent<Resource>& resource : stopped) {
    going.insert(resource.Get());
  }
  size_t were_blocking = 0;
  blocking_.EraseIf([&going, &were_blocking](Resource* item) {
    if (!going.contains(item)) {
      return false;
    }
    ++were_blocking;
    return true;
  });
  resources_.EraseIf([&going](Resource* item) { return going.contains(item); });
  if (Document* const document = document_.Get()) {
    for (size_t i = 0; i < were_blocking; ++i) {
      document->DecrementLoadEventDelayCount();
    }
  }
  for (const cppgc::Persistent<Resource>& resource : stopped) {
    resource->Finish(kAborted);
  }
  // None that waits starts as these end.
  scheduler_.SetHeld(true);
  for (base::OnceClosure& cancel : cancels) {
    std::move(cancel).Run();
  }
  scheduler_.SetHeld(false);
}

bool ResourceFetcher::MayStartLoads() const {
  const Document* const document = document_.Get();
  return document && document->DefaultView();
}

void ResourceFetcher::PostTask(base::OnceClosure task) {
  Document* const document = document_.Get();
  Window* const window = document ? document->DefaultView() : nullptr;
  if (WindowTasks* const tasks = window ? window->GetTasks() : nullptr) {
    tasks->PostTask(TaskType::kInternalLoading, std::move(task));
  }
}

void ResourceFetcher::CancelLoad(Resource& resource) {
  base::OnceClosure cancel = resource.TakeCancelLoad();
  if (!cancel) {
    return;
  }
  // A cancelled resource fails, and goes from the document's resources, as
  // Blink's memory cache lets one go, so the next request fetches again.
  resource.Finish(kAborted);
  LoadFinished(resource);
  resources_.EraseIf([&resource](Resource* item) { return item == &resource; });
  std::move(cancel).Run();
}

void ResourceFetcher::MakePreloadedResourceBlockIfNeeded(
    Resource& resource,
    const FetchParameters& params) {
  // A link preload that a request of a load-blocking type matches while it
  // loads holds the load event back from then on, once, as Blink moves its
  // loader out of non_blocking_loaders_.
  if (!resource.IsLoading() || !IsLoadEventBlockingResourceType(params.type) ||
      std::ranges::any_of(blocking_.ToStdVector(), [&resource](Resource* item) {
        return item == &resource;
      })) {
    return;
  }
  blocking_.push_back(&resource);
  if (Document* const document = document_.Get()) {
    document->IncrementLoadEventDelayCount();
  }
}

void ResourceFetcher::RemoveFromMemoryCache(Resource& resource) {
  resource.RemoveFromMemoryCache();
  // Blink keeps a preload apart for the one request that takes it.
  if (!resource.IsUnusedPreload()) {
    resources_.EraseIf(
        [&resource](Resource* cached) { return cached == &resource; });
  }
}

void ResourceFetcher::LoadFinished(Resource& resource) {
  // FinishAsError() and ImageResource::DecodeError() remove it. For other URLs
  // and types CanUse() says whether a request takes one that failed.
  if (resource.GetType() == ResourceType::kImage && resource.ErrorOccurred() &&
      resource.Url().SchemeIs(url::kDataScheme)) {
    RemoveFromMemoryCache(resource);
  }
  bool was_blocking = false;
  blocking_.EraseIf([&resource, &was_blocking](Resource* item) {
    if (was_blocking || item != &resource) {
      return false;
    }
    was_blocking = true;
    return true;
  });
  Document* const document = document_.Get();
  if (was_blocking && document) {
    document->DecrementLoadEventDelayCount();
  }
}

void ResourceFetcher::ScheduleStaleRevalidate(Resource& resource) {
  if (resource.StaleRevalidationStarted()) {
    return;
  }
  resource.SetStaleRevalidationStarted();
  // A resource that the Session did not fetch, such as a blob: URL's, has
  // none.
  StaleRevalidator revalidator = resource.TakeStaleRevalidator();
  if (!revalidator) {
    return;
  }
  std::move(revalidator)
      .Run(base::BindOnce(
          [](const cppgc::WeakPersistent<Resource>& stale) {
            if (stale) {
              stale->RemoveFromMemoryCache();
            }
          },
          cppgc::WeakPersistent<Resource>(&resource)));
}

void ResourceFetcher::ForgetEndedImages() {
  not_loaded_images_.EraseIf(
      [](const Resource* image) { return !image || image->IsLoaded(); });
}

void ResourceFetcher::UpdateImagePriorities() {
  ForgetEndedImages();
  // Filled once an image needs it.
  std::optional<absl::flat_hash_set<const Resource*>> visible_by_styles;
  for (Resource* const image : not_loaded_images_.ToVector()) {
    // One may have ended as another was raised.
    if (!image || !image->IsLoading()) {
      continue;
    }
    image_fetched_ = true;
    if (!CanRaiseImage(*image)) {
      continue;
    }
    ImageVisibility visibility = image->GetImageVisibility();
    if (visibility == ImageVisibility::kByStyles) {
      if (!visible_by_styles) {
        document_->EnsureStyleImages().AddVisibleImages(
            visible_by_styles.emplace());
      }
      visibility = visible_by_styles->contains(image)
                       ? ImageVisibility::kVisible
                       : ImageVisibility::kNotVisible;
    }
    const FetchPriority priority = ImagePriority(
        visibility == ImageVisibility::kVisible, image->PriorityHint());
    if (priority > image->Priority()) {
      image->DidChangePriority(priority);
    }
  }
}

// The network service of Chrome also has a scheduler, which sends the requests
// that wait for an HTTP/1.1 connection by their priorities. //net alone does
// not, so there a new one changes nothing.
bool ResourceFetcher::MayShowNewPriority(const Resource& resource) const {
  // One that waits may start sooner.
  if (resource.RequestedUrl().is_empty()) {
    return true;
  }
  Window* const window = document_->DefaultView();
  const Fetcher* const fetcher = window ? window->GetFetcher() : nullptr;
  return fetcher && fetcher->MayShowPriority(resource.RequestedUrl());
}

bool ResourceFetcher::NeedsLayoutForImages() const {
  return std::ranges::any_of(
      not_loaded_images_.ToVector(), [this](const Resource* image) {
        return image && image->IsLoading() && CanRaiseImage(*image) &&
               image->MayShowImage() && MayShowNewPriority(*image);
      });
}

void ResourceFetcher::DidLoadImage(Resource& image) {
  if (PaintTiming* const timing =
          document_ ? document_->GetPaintTiming() : nullptr) {
    timing->DidLoadImage(image);
  }
}

void ResourceFetcher::AddLoadingImagesTo(
    WeakHeapVector<Resource>& images) const {
  for (Resource* const image : not_loaded_images_.ToVector()) {
    if (image && image->IsLoading()) {
      images.push_back(image);
    }
  }
}

bool ResourceFetcher::DidUpdateImagesInFrame() {
  ForgetEndedImages();
  bool needs_another = false;
  for (Resource* const image : not_loaded_images_.ToVector()) {
    if (!image || !image->IsLoading() || !CanRaiseImage(*image)) {
      continue;
    }
    if (MayShowNewPriority(*image)) {
      needs_another = true;
    } else {
      image->SetMissedLayout(true);
    }
  }
  return needs_another;
}

FetchPriority ResourceFetcher::ComputeLoadPriority(
    const FetchParameters& params) {
  FetchPriority priority = TypeToPriority(params.type);
  // Resources before the first image that the preload scanner finds are
  // early in the document, and those after it late.
  if (params.type == ResourceType::kImage && !params.is_link_preload) {
    image_fetched_ = true;
  }
  const bool late_document_from_preload_scanner =
      params.speculative_preload_type == SpeculativePreloadType::kInDocument &&
      image_fetched_;
  // A preloaded font does not take precedence over critical style sheets or
  // parser-blocking scripts.
  if (params.type == ResourceType::kFont && params.is_link_preload) {
    priority = FetchPriority::kHigh;
  }
  if (params.type == ResourceType::kScript) {
    // A lazy classic script, async, deferred or inserted, is kLow, and a
    // late one that the scanner found kMedium. A module script keeps kHigh.
    if (!params.module_destination) {
      if (params.lazy) {
        priority = FetchPriority::kLow;
      } else if (late_document_from_preload_scanner) {
        priority = FetchPriority::kMedium;
      }
    }
  } else if (params.type == ResourceType::kCSSStyleSheet &&
             late_document_from_preload_scanner) {
    // A late style sheet that the scanner found blocks no rendering.
    priority = FetchPriority::kMedium;
  } else if (params.lazy) {
    priority = FetchPriority::kVeryLow;
  }
  priority = AdjustPriorityWithPriorityHintAndRenderBlocking(
      priority, params.type, params.priority_hint, params.render_blocking);
  // AdjustImagePriority(): the first five images that the preload scanner
  // finds in the document and that are not small go at kMedium.
  if (params.type == ResourceType::kImage) {
    bool is_small_image = false;
    if (params.resource_width && params.resource_height) {
      is_small_image = *params.resource_width * *params.resource_height <=
                       kSmallImageMaxSize;
    } else if (params.resource_width == 0.0f ||
               params.resource_height == 0.0f) {
      is_small_image = true;
    }
    if (params.speculative_preload_type ==
            SpeculativePreloadType::kInDocument &&
        !params.is_link_preload && boosted_image_count_ < kBoostedImageTarget &&
        !is_small_image) {
      ++boosted_image_count_;
      if (priority < FetchPriority::kMedium &&
          params.priority_hint == FetchPriorityHint::kAuto) {
        priority = FetchPriority::kMedium;
      }
    }
  }
  return priority;
}

}  // namespace mitto
