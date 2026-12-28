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
//
// A document's fetches for its elements and its module scripts, as Blink's
// ResourceFetcher makes them: each request's priority, data: URLs answered in
// the Page as Blink answers them in the renderer, and the document's
// resources, which a request of the same URL reuses as Blink's rules allow,
// such as the HTML Standard's list of available images.
//
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_fetcher.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_request_utils.cc
// Upstream: third_party/blink/renderer/core/loader/preload_helper.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/stale_revalidation_resource_client.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_loader.cc
// Upstream: third_party/blink/renderer/core/loader/resource/image_resource.cc

#ifndef MITTO_DOM_RESOURCE_FETCHER_H_
#define MITTO_DOM_RESOURCE_FETCHER_H_

#include <memory>
#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_load_scheduler.h"
#include "mitto/dom/subresource_integrity.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
struct RequestCSPOptions;

// Blink's FetchParameters::SpeculativePreloadType: whether the preload
// scanner made the request, and from where.
enum class SpeculativePreloadType {
  kNotSpeculative,
  kInDocument,
  kInserted,
};

// What an element asks for, as Blink's FetchParameters holds it.
struct FetchParameters {
  FetchParameters();
  FetchParameters(const FetchParameters&);
  FetchParameters& operator=(const FetchParameters&);
  ~FetchParameters();

  GURL url;
  ResourceType type = ResourceType::kImage;
  // The request's mode and credentials mode: no-cors and include unless a
  // crossorigin attribute asks for cors.
  FetchMode mode = FetchMode::kNoCors;
  FetchCredentialsMode credentials = FetchCredentialsMode::kInclude;
  FetchReferrerPolicy referrer_policy = FetchReferrerPolicy::kDefault;
  // kClientReferrer for the document's URL, or a URL of the document's
  // origin, such as an importing style sheet's. A module's can also be
  // kNoReferrer, or the URL of a response of another origin that the
  // document has had, as the module that imports it.
  std::string referrer = kClientReferrer;
  // Set for a module script's fetch, a script resource that
  // FetchParameters::SetModuleScript() marks: the destination of its module
  // type, which the Session sends as a module. ComputeLoadPriority() lowers
  // only a classic script, so a module goes at a script's priority, whatever
  // its scheduling.
  std::optional<FetchDestination> module_destination;
  FetchPriorityHint priority_hint = FetchPriorityHint::kAuto;
  // FetchParameters::kLazyLoad, as an async script or a lazy image has.
  bool lazy = false;
  // The element's width and height, which say whether an image is small.
  std::optional<float> resource_width;
  std::optional<float> resource_height;
  SpeculativePreloadType speculative_preload_type =
      SpeculativePreloadType::kNotSpeculative;
  bool is_link_preload = false;
  bool render_blocking = false;
  // Whether its fetch holds the document's load event back, as one of a
  // load-blocking type does in Blink, but for an image that was lazy, which
  // FetchParameters::SetLazyImageNonBlocking() lets go.
  bool load_blocking = true;
  // FetchParameters::SetLazyImageDeferred(): an image that loads once a request
  // without this asks for it.
  bool defer_image_load = false;
  // The integrity metadata that its element gives, which only a resource
  // fetched with the same serves.
  IntegrityMetadataSet integrity;
  // The encoding that decodes its text unless its response or a byte order
  // mark names another, as FetchParameters::SetCharset() gives a resource.
  std::string charset;
  // ResourceLoaderOptions::initiator_info's name, which its entry of the
  // Performance Timeline gives as its initiator type: the local name of the
  // element that asks, "link" for a link's load, or "css" for an import.
  std::u16string initiator_name;
  // Whether a style sheet that the document may not read asks for it, which
  // gives it no entry.
  bool from_origin_dirty_style_sheet = false;
  // ResourceRequest's UseStreamOnResponse(), which StartPreload() of
  // PreloadHelper sets for a fetch's and a text track's preload, as for
  // fetch(): a stale revalidation, a copy of its request, then has an entry
  // only if it fails.
  bool use_stream_on_response = false;
  // What of a script's request the document's policies look at besides its
  // URL, as ResourceLoaderOptions carry it: its element's nonce, and whether a
  // parser inserted the element.
  std::u16string nonce;
  ParserDisposition parser_disposition = ParserDisposition::kParserInserted;
  // Whether a srcset or a picture element chose an image's URL, as Blink's
  // ImageLoader and preload scanner make its request context IMAGE_SET.
  bool image_set = false;
  // The destination of an object's or an embed's image, kObject or kEmbed,
  // whose request context is OBJECT or EMBED, as Blink's ImageLoader sets
  // them for an element that no srcset or picture chose for.
  std::optional<FetchDestination> plugin_destination;
  // Whether it skips service workers, as Blink's ImageLoader has a plugin
  // element's image do, whatever chose its URL. A Page has no service
  // workers, but a resource of a request that skips them serves no request
  // that does not, nor the other way, as Resource::CanReuse() refuses with
  // kPreventDifferentSkipServiceWorkerResourceReuse, on by default.
  bool skip_service_worker = false;
  // Whether the Session upgrades its redirects to http: URLs, which
  // RequestResource() works out as Blink's
  // PopulateResourceRequestBeforeCacheAccess() does.
  bool upgrade_if_insecure = false;
};

// PreloadHelper::GetResourceTypeFromAsAttribute(), for a lower-case `as`.
std::optional<ResourceType> ResourceTypeFromAsAttribute(std::u16string_view as);

class ResourceFetcher final : public cppgc::GarbageCollected<ResourceFetcher> {
 public:
  explicit ResourceFetcher(Document& document);
  ResourceFetcher(const ResourceFetcher&) = delete;
  ResourceFetcher& operator=(const ResourceFetcher&) = delete;
  ~ResourceFetcher();

  void Trace(cppgc::Visitor* visitor) const;

  // Blink's RequestResource(): the document's resource of the URL, after
  // upgrade-insecure-requests or Chrome's upgrade of an image has made it
  // https:, if Blink would reuse it, or a new one, which starts loading at
  // once. A data: URL loads before it returns. A font waits for
  // Resource::StartLoadIfNeeded(), also one of a data: URL, unless a link
  // preloads it. Null for a request that never starts, such as one of a
  // document without a Session, or a data: URL that does not parse.
  Resource* RequestResource(const FetchParameters& params);

  // The document's resource of `url`, an HTTP URL's fragment aside, if it has
  // one that a request may take, of those that Blink's memory cache keeps
  // under the cache identifier of `type`: GetSVGCacheIdentifier() keeps an
  // SVG document's apart from every other type's.
  Resource* CachedResource(const GURL& url,
                           ResourceType type = ResourceType::kImage) const;
  // MemoryCache::Contains(): whether `resource` is that one of its own URL and
  // type, not one whose place a newer one took or whose blob: URL is revoked.
  bool IsInMemoryCache(const Resource& resource) const;
  // Lets the resources of `url`, its fragment aside, go from those a later
  // request may take, as MemoryCache::RemoveURLFromCache() lets a revoked
  // blob: URL's go: a load that has its resource goes on, and an unused
  // preload, which Blink keeps apart, stays.
  void RemoveUrlFromCache(const GURL& url);
  // MemoryCache::Remove(): no request takes `resource` any more, but the one
  // that an unused preload is for.
  void RemoveFromMemoryCache(Resource& resource);
  // ClearPreloads(kClearSpeculativeMarkupPreloads), once the parser has
  // finished: the preload scanner's preloads that nothing has used go from
  // those a later request may take, as Blink lets them go from its preloads
  // and its memory cache, so the next request fetches again, whether or not
  // the preload loaded, and so do the older resources of its URL, which
  // Blink's memory cache let go once the preload took their place, but for a
  // link preload, which one request still takes. A load that has its
  // resource goes on.
  void ClearSpeculativeMarkupPreloads();

  // Blink's MatchPreload() of a request whose response streams, as fetch()'s
  // does: the unused link preload of the URL and type, which the request now
  // uses, if its integrity metadata and Resource::CanReuse() allow it. The
  // caller checks what else CanReuse() wants: a GET with no keepalive and no
  // header of a conditional request. Null for none, and for a preload whose
  // response was a 304, which is used up all the same.
  Resource* MatchPreload(const FetchParameters& params);

  // Blink's ComputeLoadPriority() of a request, which counts the images that
  // the preload scanner found.
  FetchPriority ComputeLoadPriority(const FetchParameters& params);

  // UpdateImagePrioritiesAndSpeculativeDecodes(), after each layout: an image
  // that loads goes on with a higher priority once a box of it is in the view
  // of its frame, and never with a lower one.
  void UpdateImagePriorities();
  // Whether a layout may raise an image that loads, which something may show,
  // such that MayShowNewPriority().
  bool NeedsLayoutForImages() const;
  // After a frame that images asked for: whether they need another after the
  // next change. An image whose new priority would not show misses the layout.
  bool DidUpdateImagesInFrame();
  // Tells the document's PaintTiming of an image that has loaded.
  void DidLoadImage(Resource& image);
  void AddLoadingImagesTo(WeakHeapVector<Resource>& images) const;

  // LoosenLoadThrottlingPolicy(): the parser inserts the body, so no fetch
  // waits for its turn any more.
  void LoosenLoadThrottlingPolicy() { scheduler_.LoosenThrottlingPolicy(); }

  // StopFetching(), as window.stop() runs it: each load of the document
  // fails as cancelled, those that wait for their turn too, which none of the
  // others' ends lets start meanwhile.
  void StopFetching();

  // Whether the document has the window that a deferred load starts in.
  bool MayStartLoads() const;
  // Has the window's loads run `task` next, or nothing once it has gone.
  void PostTask(base::OnceClosure task);

 private:
  class ResourceLoader;

  // The rest of RequestResource(), of the request after its upgrade, which
  // the report-only policies have held as it was: CanRequest(), then the
  // resource.
  Resource* RequestUpgradedResource(
      const FetchParameters& params,
      ContentSecurityPolicy::RequestContext request_context,
      const RequestCSPOptions& csp_options);

  // The newest link preload of `url`, its fragment aside, and `type` that
  // nothing has used, as Blink keys its preloads by both.
  Resource* UnusedPreload(const GURL& url, ResourceType type) const;
  // Whether Blink's DetermineRevalidationPolicy() uses `existing` for
  // `params`.
  bool CanUse(const Resource& existing, const FetchParameters& params) const;
  // Whether `resource` is the one that the document asked for last at its
  // URL, its fragment aside, of any type, Blink's cached_resources_map_ entry
  // of the URL.
  bool IsLastAsked(const Resource& resource) const;
  // Whether `resource` is of a blob: URL that a context has revoked, which a
  // later request does not take, unless it is an unused preload.
  static bool IsRevokedBlob(const Resource& resource);
  // The request of `resource`, as the document is when it is asked for.
  FetchRequestData MakeRequest(const Resource& resource,
                               const FetchParameters& params);
  void StartLoad(Resource& resource,
                 const FetchParameters& params,
                 FetchRequestData request);
  // ResourceLoader::Run(): the scheduler lets the fetch of `resource` start,
  // `queued` if not at once, as StartLoad() asks for it.
  void RunLoad(Resource& resource,
               FetchRequestData request,
               std::optional<BlobUrlRegistry::Entry> blob,
               std::unique_ptr<ResourceLoader> loader,
               bool queued);
  // Before the request of `resource` follows a redirect to `url`: a layout that
  // an image has missed comes now, if its next server may see the priority.
  void DidRedirect(Resource& resource, const GURL& url);
  // Takes the images that have ended, or that the collector took, from those
  // that load.
  void ForgetEndedImages();
  // Whether a new priority of `resource`, which loads, would show: to its
  // server, or as it goes sooner.
  bool MayShowNewPriority(const Resource& resource) const;
  // The fetch of `resource` has ended, and lets the load event go if it held
  // it back.
  void LoadFinished(Resource& resource);
  // ScheduleStaleRevalidate(): sends the stale revalidation of `resource`, once
  // at most, after which it leaves the memory cache, as
  // StaleRevalidationResourceClient removes it, so the next request of its URL
  // goes to the Session, whose HTTP cache the revalidation has brought up to
  // date.
  void ScheduleStaleRevalidate(Resource& resource);
  // MakePreloadedResourceBlockIfNeeded(): a link preload that a request of
  // a load-blocking type takes while it loads holds the load event back.
  void MakePreloadedResourceBlockIfNeeded(Resource& resource,
                                          const FetchParameters& params);
  // Blink's AllClientsAndObserversRemoved(): a load that nothing uses is
  // cancelled from a task, unless something uses it by then.
  void ScheduleCancel(Resource& resource);
  void CancelLoad(Resource& resource);

  friend class Resource;

  cppgc::WeakMember<Document> document_;
  // The document's resources, Blink's cached_resources_map_, newest last.
  HeapVector<Resource> resources_;
  // The resources whose fetch holds the document's load event back.
  HeapVector<Resource> blocking_;
  // The images that load, or will once they stop waiting, until the first
  // look at them after they have ended. It holds none, as one whose
  // load is cancelled may go before that look.
  WeakHeapVector<Resource> not_loaded_images_;
  // Whether the preload scanner has asked for an image, after which it
  // lowers late scripts and style sheets.
  bool image_fetched_ = false;
  // How many requests have taken a resource, which numbers each one's last.
  uint64_t asks_ = 0;
  int boosted_image_count_ = 0;
  ResourceLoadScheduler scheduler_;
  // The load that StartLoad() asks the scheduler for, while it asks.
  std::optional<ResourceLoadScheduler::ClientId> starting_load_;
};

}  // namespace mitto

#endif  // MITTO_DOM_RESOURCE_FETCHER_H_
