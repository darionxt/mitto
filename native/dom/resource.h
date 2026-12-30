// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Copyright 2024 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile, Inc.
// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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
// What a document fetches for its elements, as Blink's Resource holds it: the
// request, the response and its body, and the clients that wait for its end.
// A document's ResourceFetcher makes each and keeps it for reuse.
//
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource.h
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_response.cc
// Upstream: third_party/blink/renderer/core/loader/resource/image_resource.cc
// Upstream: third_party/blink/renderer/core/loader/resource/image_resource_content.cc
// Upstream: third_party/blink/renderer/core/loader/resource/svg_document_resource.cc
// Upstream: third_party/blink/renderer/core/loader/preload_helper.cc
// Upstream: third_party/blink/renderer/core/loader/resource/script_resource.cc
// Upstream: third_party/blink/renderer/core/loader/resource/font_resource.h
// Upstream: third_party/blink/renderer/core/loader/resource/font_resource.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/script_streamer.cc

#ifndef MITTO_DOM_RESOURCE_H_
#define MITTO_DOM_RESOURCE_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/time/time.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/image_header.h"
#include "mitto/dom/subresource_integrity.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace fonts {
class FontCustomPlatformData;
}  // namespace fonts

class Document;
class ExecutionContext;
class Resource;
class ResourceFetcher;

// net::ERR_BLOCKED_BY_CLIENT, which the Page program, with no //net, cannot
// name: what a request that an access check refuses ends with, or that one of
// its redirects does, as ResourceError::CancelledDueToAccessCheckError().
inline constexpr int kBlockedByClient = -20;

// net::ERR_HTTP_RESPONSE_CODE_FAILURE, which the Page program cannot name
// either: what a load that its response's status fails ends with, as
// ResourceError::HttpError().
inline constexpr int kHttpResponseCodeFailure = -379;

// Blink's ResourceType, of those a Page fetches through its ResourceFetcher.
enum class ResourceType {
  kImage,
  kCSSStyleSheet,
  kScript,
  kFont,
  // What a preload as fetch asks for.
  kRaw,
  // What a link with rel prefetch asks for.
  kLinkPrefetch,
  // An XSLT style sheet that an xml-stylesheet processing instruction asks
  // for, of the Request Kind xslt.
  kXSLStyleSheet,
  // The other document that an SVG use element names, an image's request in
  // mode same-origin.
  kSVGDocument,
  // A text track, which a link with rel preload and as track asks for, as
  // Blink's RawResource::FetchTextTrack() does, of the Request Kind track.
  kTextTrack,
};

// Blink's ResourceStatus.
enum class ResourceStatus {
  // A font's that a rule or a script names, until text uses it, and an
  // image's that only lazy elements name, until one comes near the viewport.
  kNotStarted,
  kPending,
  kCached,
  kLoadError,
  kDecodeError,
};

// Whether an image is in the view of its frame, by what shows it.
enum class ImageVisibility {
  kNotVisible,
  // The boxes whose styles name it say, among which StyleImages looks.
  kByStyles,
  kVisible,
};

// Hears of a resource's end. The resource holds its clients weakly.
class ResourceClient : public cppgc::GarbageCollectedMixin {
 public:
  // Once the resource has all of its body, or failed, and at once for one
  // added after that.
  virtual void NotifyFinished(Resource& resource) = 0;
  // Once its response has started, as RawResourceClient::ResponseReceived()
  // hears it.
  virtual void ResponseReceived(Resource& resource) {}
  // Each time more of its body has come, as ImageResourceContent tells its
  // observers that the image changed.
  virtual void DataReceived(Resource& resource) {}
  // FontResourceClient: 100 ms, and then 3 s, have passed since text first
  // asked for the font, which still loads.
  virtual void FontLoadShortLimitExceeded(Resource& resource) {}
  virtual void FontLoadLongLimitExceeded(Resource& resource) {}
  // Whether the client shows an image in a box, or will once the page is laid
  // out.
  virtual bool MayShowImage() const;
  // ImageResourceObserver::ComputeResourcePriority(), just after a layout.
  virtual ImageVisibility GetImageVisibility() const;
};

// FontResource's LoadLimitState: how long text has waited for a font.
enum class FontLoadLimit {
  kLoadNotStarted,
  kUnderLimit,
  kShortLimitExceeded,
  kLongLimitExceeded,
};

class Resource : public cppgc::GarbageCollected<Resource> {
 public:
  Resource(ResourceType type,
           GURL url,
           FetchMode mode,
           FetchCredentialsMode credentials);
  Resource(const Resource&) = delete;
  Resource& operator=(const Resource&) = delete;
  ~Resource();

  void Trace(cppgc::Visitor* visitor) const;

  ResourceType GetType() const { return type_; }
  // The URL it was requested at, which redirects do not change.
  const GURL& Url() const { return url_; }
  FetchMode Mode() const { return mode_; }
  FetchCredentialsMode Credentials() const { return credentials_; }
  // Larger than that of each resource made before it, in any document.
  uint64_t Number() const { return number_; }
  ResourceStatus GetStatus() const { return status_; }
  bool StillNeedsLoad() const { return status_ == ResourceStatus::kNotStarted; }
  bool IsLoading() const { return status_ == ResourceStatus::kPending; }
  bool IsLoaded() const { return !StillNeedsLoad() && !IsLoading(); }
  bool ErrorOccurred() const {
    return status_ == ResourceStatus::kLoadError ||
           status_ == ResourceStatus::kDecodeError || failed_by_import_;
  }
  // Whether it failed on its way, as a CORS check does, not in its body.
  bool LoadFailed() const { return status_ == ResourceStatus::kLoadError; }
  // ResourceResponse::IsCorsSameOrigin(): whether a response came that the
  // document may read. Resource::FinishAsError() makes the type of one that
  // never came an error.
  bool IsCorsSameOrigin() const {
    return !response_.opaque && !(LoadFailed() && response_.status == 0);
  }
  // The net error it failed with, 0 for none.
  int NetError() const { return net_error_; }
  // Whether its body, once it has all come, matched every digest that its
  // response's Unencoded-Digest line asserts, as
  // Resource::CheckResourceIntegrity() checks them first; true without any.
  bool PassedUnencodedDigests() const { return passed_unencoded_digests_; }
  // Resource::CheckResourceIntegrity(), once its body has all come: whether
  // it passed those digests and then the integrity metadata that its request
  // captured, and the console errors of the check, which name the URL that it
  // was requested at. A load that failed passes nothing and reports nothing.
  // Each element that takes it decides whether to send the report and to
  // honour the result, as Blink's IntegrityReport goes to each.
  bool PassedIntegrityChecks() const { return passed_integrity_checks_; }
  const std::vector<std::string>& IntegrityReport() const {
    return integrity_report_;
  }
  // Resource::ForceIntegrityChecks(): whether every element that takes it
  // honours its result, even with no metadata of its own: a link preload's,
  // and one whose response asserts digests.
  bool ForceIntegrityChecks() const {
    return is_link_preload_ || !response_.unencoded_digests.empty();
  }
  // StyleRuleImport::NotifyFinished(): an import that its integrity failed
  // sets its status to a load error, which each element that takes it sees,
  // but which leaves it in the memory cache, where a load that failed on its
  // way would not stay (LoadFailed()).
  void SetFailedByImport() { failed_by_import_ = true; }

  // The response, once it has started: its head, its MIME type essence in
  // lower case, and its body, which an image does not keep.
  const FetchResponseHead& Response() const { return response_; }
  int HttpStatus() const { return response_.status; }
  // When the response came, as Blink's response_timestamp_ keeps it.
  base::Time ResponseTime() const { return response_time_; }
  const std::string& MimeType() const { return mime_type_; }
  const std::string& Body() const { return body_; }

  // FontResource::GetCustomFontData(): the font of the body, which the first
  // call makes once all of it has come, or null for a load that failed. A body
  // that no font can be made of makes it a decode error, and
  // OtsParsingMessage() then says why, if it was not empty.
  const scoped_refptr<const fonts::FontCustomPlatformData>& GetCustomFontData();
  const std::string& OtsParsingMessage() const { return ots_parsing_message_; }
  // SVGResourceDocumentContent::GetDocument(): the document of the body, which
  // the first call parses for the <use> elements of `user`, or null for a load
  // that has not ended or failed.
  Document* GetSvgDocument(Document& user);
  // FontResource::StartLoadLimitTimersIfNecessary(), once text asks for the
  // font, which a preload may have loaded for a while by then.
  void StartLoadLimitTimersIfNecessary(ExecutionContext& context);

  // An image's header, once it has loaded without a decode error.
  const std::optional<ImageHeader>& Image() const { return image_; }
  bool HasImage() const { return image_.has_value(); }
  // ImageResourceContent::ContentSizeForEntropy(): how long the image's body
  // is, by its response or else as it came.
  uint64_t ContentSizeForEntropy() const;
  // When its load ended, or null.
  base::TimeTicks LoadEnd() const { return load_end_; }

  // The integrity metadata it was requested with, which a request with
  // other metadata does not reuse it for.
  const IntegrityMetadataSet& Integrity() const { return integrity_; }
  void SetIntegrity(IntegrityMetadataSet integrity) {
    integrity_ = std::move(integrity);
  }

  // The encoding of the request that made it, which decodes its text for
  // each element that takes it, as Blink's resource keeps its decoder.
  const std::string& Charset() const { return charset_; }
  void SetCharset(std::string charset) { charset_ = std::move(charset); }

  // The referrer policy that its request went with, the document's for one
  // that left it to the document, as a sheet's imports take it.
  FetchReferrerPolicy ReferrerPolicy() const { return referrer_policy_; }
  void SetReferrerPolicy(FetchReferrerPolicy policy) {
    referrer_policy_ = policy;
  }

  // Whether a link preload or the preload scanner made it, and no other
  // request has used it yet.
  bool IsUnusedPreload() const { return is_unused_preload_; }
  void SetIsUnusedPreload(bool unused) { is_unused_preload_ = unused; }
  // Whether a link preload made it, which holds the load event back only
  // once a request takes it.
  bool IsLinkPreload() const { return is_link_preload_; }
  void SetIsLinkPreload(bool link_preload) { is_link_preload_ = link_preload; }
  // Whether its request skipped service workers, as a plugin element's image
  // does, which Blink's Resource::CanReuse() asks to match.
  bool SkipsServiceWorker() const { return skips_service_worker_; }
  void SetSkipsServiceWorker(bool skips) { skips_service_worker_ = skips; }
  // Whether the memory cache still has it, as Blink's MemoryCache keeps one
  // resource of a URL: a link preload whose place a newer resource of its URL
  // took is handed over once, by MatchPreload(), but no request after that
  // takes it.
  bool InMemoryCache() const { return in_memory_cache_; }
  void RemoveFromMemoryCache() { in_memory_cache_ = false; }
  // When its fetcher's document last asked for it, counted in requests, as
  // Blink's cached_resources_map_ keeps the last resource of each URL.
  uint64_t LastAsked() const { return last_asked_; }
  void SetLastAsked(uint64_t asked) { last_asked_ = asked; }
  // Resource::ShouldRevalidateStaleResponse(), which a request that uses it
  // asks: whether its response has outlived its freshness, by Blink's own
  // reckoning of its age now, and says that stale-while-revalidate lets it be
  // used, as Blink asks of each response of its redirect chain too, which a
  // resource here does not keep.
  bool ShouldRevalidateStaleResponse() const;
  // Resource::ShouldIgnoreHTTPStatusCodeErrors(): whether a response of a
  // status of 400 or more serves it, as one does an image, a fetch's preload
  // and a text track, where ResourceLoader::DidReceiveResponse() fails any
  // other's load.
  bool ShouldIgnoreHTTPStatusCodeErrors() const;
  // Whether its response's status fails its load, as
  // ResourceLoader::DidReceiveResponse() fails it once the response reaches
  // Blink: one of 400 or more, of a resource that does not ignore it.
  bool StatusFailsLoad() const;
  // Whether the BackgroundResponseProcessor of a document's
  // BackgroundURLLoader keeps its response from Blink until all of its body
  // has come: BackgroundFontProcessor a font's, and
  // BackgroundResourceScriptStreamer a script's while V8 streams it.
  bool ProcessorHoldsResponse() const;
  // Whether the streamer takes it as a module, whose response it takes only
  // with a JavaScript MIME type, as ScriptTypeForStreamingTask() decides when
  // its load starts.
  void SetStreamsAsModule(bool streams_as_module) {
    streams_as_module_ = streams_as_module;
  }
  // Whether its stale revalidation has started, which it has at most once,
  // and what sends it, once the response of a load that allowed a stale
  // response has started.
  bool StaleRevalidationStarted() const { return stale_revalidation_started_; }
  void SetStaleRevalidationStarted() { stale_revalidation_started_ = true; }
  void SetStaleRevalidator(StaleRevalidator revalidator) {
    stale_revalidator_ = std::move(revalidator);
  }
  StaleRevalidator TakeStaleRevalidator() {
    return std::move(stale_revalidator_);
  }
  // For a blob: URL, how many revokes from another partition it had had as
  // the load started (BlobUrlRegistry::Entry::revokes_from_other_partitions).
  uint32_t BlobUrlRevokes() const { return blob_url_revokes_; }
  void SetBlobUrlRevokes(uint32_t revokes) { blob_url_revokes_ = revokes; }

  void AddClient(ResourceClient* client);
  // Removes one of `client`. A load that loses its last client is cancelled
  // soon, as Blink's is.
  void RemoveClient(ResourceClient* client);
  bool HasClients() const;

  // What the document's fetcher keeps: itself, and what cancels the fetch
  // while it runs.
  void SetFetcher(ResourceFetcher* fetcher) { fetcher_ = fetcher; }
  void SetCancelLoad(base::OnceClosure cancel) {
    cancel_load_ = std::move(cancel);
  }
  base::OnceClosure TakeCancelLoad() { return std::move(cancel_load_); }

  // The priority and the hint of its request.
  FetchPriority Priority() const { return priority_; }
  FetchPriorityHint PriorityHint() const { return priority_hint_; }
  void SetPriority(FetchPriority priority, FetchPriorityHint hint) {
    priority_ = priority;
    priority_hint_ = hint;
  }
  // What tells the load of a new priority while it runs or waits.
  using PriorityCallback = base::RepeatingCallback<void(FetchPriority)>;
  void SetPriorityCallback(PriorityCallback callback) {
    priority_callback_ = std::move(callback);
  }
  void DidChangePriority(FetchPriority priority);
  // Where its request has gone, by now after a redirect, or empty while it
  // waits.
  const GURL& RequestedUrl() const { return requested_url_; }
  void SetRequestedUrl(const GURL& url) { requested_url_ = url; }
  // Whether a frame laid out nothing for it, an image, as its server would not
  // have seen the new priority.
  bool MissedLayout() const { return missed_layout_; }
  void SetMissedLayout(bool missed) { missed_layout_ = missed; }
  // Whether one of its clients may show it.
  bool MayShowImage() const;
  // ImageResourceContent::PriorityFromObservers(): the most that one of its
  // clients says.
  ImageVisibility GetImageVisibility() const;
  // Has the load wait for StartLoadIfNeeded(), which runs `start_load`.
  using LoadStarter =
      base::OnceCallback<void(ResourceFetcher&, Resource&, bool load_blocking)>;
  void DeferLoad(LoadStarter start_load);
  // ResourceFetcher::StartLoad() of a deferred load, or nothing once it has
  // started or its document has no window. It holds the load event back as
  // FetchParameters::load_blocking of the request that starts it says. Layout
  // may ask for it, so the clients of one that ends at once hear of it from a
  // task.
  void StartLoadIfNeeded(bool load_blocking);

  // Ends it before its request goes, with kBlockedByClient, and whether it
  // ended so, where one that a redirect ended with that has had a request.
  void Block();
  bool IsBlocked() const { return blocked_; }

  // What the fetch hears, in order.
  void ResponseReceived(FetchResponseHead head, std::string mime_type);
  void AppendData(const std::string& bytes);
  // AppendData() from the resource's loader, as ImageResource::AppendData()
  // hands each part of an image's body to the decoders at once while its size
  // is unknown, which it is until a decoder takes it: false, having told no
  // client, once enough of a bitmap's body has come to choose a decoder by
  // and none takes it, which the loader then ends as
  // ImageResource::DecodeError() does (FinishAsDecodeError()). An SVG image,
  // which Blink's SVGImage reads only once all of it has come, never fails
  // so.
  [[nodiscard]] bool AppendDataFromLoader(const std::string& bytes);
  // 0 when all of the body has come, or else a net error.
  void Finish(int net_error);
  // ImageResource::DecodeError() of an image whose load still runs: it ends
  // as a decode error, which passes no integrity check and reports none, as
  // Resource::CheckResourceIntegrity() takes a load that failed, and keeps
  // nothing of its body.
  void FinishAsDecodeError();

 private:
  // AppendData()'s steps: the body takes `bytes`, then each client hears.
  void AppendBody(const std::string& bytes);
  void NotifyDataReceived();
  void NotifyFinished();
  void DidPassLoadLimit(FontLoadLimit limit);
  // BackgroundJSStreamManager::TryStartStreaming(), once the first 4 bytes of
  // the body have come: whether V8 streams the script in its encoding.
  bool StreamerTakesEncoding() const;

  const ResourceType type_;
  const GURL url_;
  const FetchMode mode_;
  const FetchCredentialsMode credentials_;
  const uint64_t number_;
  ResourceStatus status_ = ResourceStatus::kPending;
  int net_error_ = 0;
  bool passed_unencoded_digests_ = true;
  bool passed_integrity_checks_ = true;
  bool failed_by_import_ = false;
  std::vector<std::string> integrity_report_;
  FetchResponseHead response_;
  base::Time response_time_;
  std::string mime_type_;
  // Whether Blink's ImageResource splits the image's response into parts, a
  // multipart/x-mixed-replace stream with a boundary.
  bool image_in_parts_ = false;
  std::string body_;
  std::optional<ImageHeader> image_;
  // How long the body was that an image does not keep.
  size_t image_size_ = 0;
  base::TimeTicks load_end_;
  scoped_refptr<const fonts::FontCustomPlatformData> font_;
  std::string ots_parsing_message_;
  cppgc::Member<Document> svg_document_;
  FontLoadLimit load_limit_ = FontLoadLimit::kLoadNotStarted;
  IntegrityMetadataSet integrity_;
  std::string charset_;
  FetchReferrerPolicy referrer_policy_ = FetchReferrerPolicy::kDefault;
  bool is_unused_preload_ = false;
  bool is_link_preload_ = false;
  bool streams_as_module_ = false;
  // StreamerTakesEncoding() of a script, which the streamer asks once.
  std::optional<bool> streamer_takes_encoding_;
  bool skips_service_worker_ = false;
  bool in_memory_cache_ = true;
  uint64_t last_asked_ = 0;
  uint32_t blob_url_revokes_ = 0;
  bool blocked_ = false;
  bool stale_revalidation_started_ = false;
  StaleRevalidator stale_revalidator_;
  WeakHeapVector<ResourceClient> clients_;
  cppgc::WeakMember<ResourceFetcher> fetcher_;
  base::OnceClosure cancel_load_;
  FetchPriority priority_ = FetchPriority::kLow;
  FetchPriorityHint priority_hint_ = FetchPriorityHint::kAuto;
  PriorityCallback priority_callback_;
  GURL requested_url_;
  bool missed_layout_ = false;
  LoadStarter start_load_;
  bool is_starting_load_ = false;
  // Whether it ended meanwhile, which the clients hear of from a task.
  bool has_untold_end_ = false;
};

// Blink's IntegrityMetadata::SetsEqual(): the same hashes and public keys,
// in any order.
bool IntegritySetsEqual(const IntegrityMetadataSet& a,
                        const IntegrityMetadataSet& b);

}  // namespace mitto

#endif  // MITTO_DOM_RESOURCE_H_
