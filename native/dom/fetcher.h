// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2001 Dirk Mueller <mueller@kde.org>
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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// 3.  Neither the name of Google, Inc. ("Google") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY GOOGLE AND ITS CONTRIBUTORS "AS IS" AND ANY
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
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All Rights Reserved.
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
// What a window's fetch() asks of the Page program: requests through the
// Session that loaded the window's document, with the document as their
// Initiator. The Page program gives the window one, and the DOM knows nothing
// of how it reaches the Session, as with the CookieJar.

#ifndef MITTO_DOM_FETCHER_H_
#define MITTO_DOM_FETCHER_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/time/time.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/subresource_integrity.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class ExecutionContext;

// The Fetch Standard's request destination: none for fetch(), image for an
// img, and json, style and text for module scripts of those types.
enum class FetchDestination {
  kEmpty,
  kScript,
  kImage,
  kJson,
  kStyle,
  kFont,
  kText,
  // A module of a module worker's graph.
  kWorker,
  // A module of a paint worklet, of the Request Kind paint_worklet.
  kPaintWorklet,
  // Not the Fetch Standard's: what the browser's favicon driver fetches, an
  // image of the Request Kind favicon.
  kFavicon,
  // Not the Fetch Standard's: what a link with rel prefetch asks for, whose
  // destination is empty, of the Request Kind prefetch.
  kPrefetch,
  // Not the Fetch Standard's: an XMLHttpRequest's, whose destination is empty,
  // of the Request Kind xhr.
  kXhr,
  // A style sheet of XSLT, of the Request Kind xslt.
  kXslt,
  // Not the Fetch Standard's: an EventSource's, whose destination is empty,
  // of the Request Kind event_source.
  kEventSource,
  // The image of an object or an embed element, as Blink's ImageLoader gives
  // the element's destination, of the Request Kinds object_image and
  // embed_image.
  kObject,
  kEmbed,
  // A text track, of the Request Kind track.
  kTrack,
};

// The Fetch Standard's request mode, of those that a page's requests have.
enum class FetchMode {
  kCors,
  kSameOrigin,
  kNoCors,
};

// The Fetch Standard's credentials mode.
enum class FetchCredentialsMode {
  kOmit,
  kSameOrigin,
  kInclude,
};

// A referrer policy, where kDefault, the empty string, leaves the document's.
enum class FetchReferrerPolicy {
  kDefault,
  kNoReferrer,
  kNoReferrerWhenDowngrade,
  kOrigin,
  kOriginWhenCrossOrigin,
  kSameOrigin,
  kStrictOrigin,
  kStrictOriginWhenCrossOrigin,
  kUnsafeUrl,
};

// The priority that a request goes at, as Blink's ResourceLoadPriority has
// it, lowest first.
enum class FetchPriority {
  kVeryLow,
  kLow,
  kMedium,
  kHigh,
  kVeryHigh,
};

// The Fetch Standard's cache mode.
enum class FetchCacheMode {
  kDefault,
  kNoStore,
  kReload,
  kNoCache,
  kForceCache,
  kOnlyIfCached,
};

// The Fetch Standard's redirect mode.
enum class FetchRedirectMode {
  kFollow,
  kError,
  kManual,
};

// A fetch priority hint, as fetch()'s priority or an element's fetchpriority
// gives it.
enum class FetchPriorityHint {
  kAuto,
  kLow,
  kHigh,
};

// The priority that Blink's ResourceFetcher gives a request whose type's own is
// kHigh, as fetch()'s and a classic script's is: kLow if it is lazy, as an
// async, deferred or script-inserted script is, then moved by `hint`, and by
// blocking rendering. Returns nullopt for kHigh, the destination's own.
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_fetcher.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_request_utils.cc
std::optional<FetchPriority> ComputeFetchPriority(bool lazy,
                                                  FetchPriorityHint hint,
                                                  bool render_blocking);

// The hint that a fetchpriority attribute's value gives, in any case: auto for
// any but "high" and "low".
// Upstream: third_party/blink/renderer/core/loader/fetch_priority_attribute.cc
FetchPriorityHint FetchPriorityHintFromAttribute(std::u16string_view value);

// The referrer policy that a referrerpolicy attribute's value or a
// RequestInit's referrerPolicy names, in any case, without the legacy
// keywords: kDefault for any other.
// Upstream: third_party/blink/renderer/platform/weborigin/security_policy.cc
FetchReferrerPolicy FetchReferrerPolicyFromString(std::u16string_view value);

// Whether header lines, as FetchResponseHead has them, say
// X-Content-Type-Options: nosniff, as Blink's ParseContentTypeOptionsHeader()
// reads the field's first value, as the Fetch Standard splits it.
// Upstream: third_party/blink/renderer/platform/network/http_parsers.cc
bool IsContentTypeOptionsNosniff(std::string_view headers);

// The referrer policy that a Referrer-Policy header names: the last of its
// comma-separated tokens that names one, without white space around it, and
// kDefault where none does, or where one is not letters and hyphens.
// Upstream: third_party/blink/renderer/platform/weborigin/security_policy.cc
FetchReferrerPolicy FetchReferrerPolicyFromHeaderValue(std::string_view value);

// The same with the legacy keywords that an img's referrerpolicy takes:
// "never" and "none", "always", "origin-when-crossorigin" and "default".
FetchReferrerPolicy FetchReferrerPolicyFromStringWithLegacyKeywords(
    std::u16string_view value);

// SecurityPolicy::GenerateReferrer(): the referrer that `referrer`, a URL
// stripped for use as one or empty for none, gives a request or navigation to
// `url` under `policy`, where kDefault is Chrome's
// strict-origin-when-cross-origin; empty for none.
GURL GenerateReferrer(FetchReferrerPolicy policy,
                      const GURL& url,
                      const GURL& referrer);

// The state of a crossorigin attribute, Blink's CrossOriginAttributeValue:
// none without one, use-credentials for that value in any case, and
// anonymous for any other.
// Upstream: third_party/blink/renderer/core/html/cross_origin_attribute.cc
enum class CrossOriginAttribute {
  kNotSet,
  kAnonymous,
  kUseCredentials,
};
CrossOriginAttribute CrossOriginAttributeFromValue(
    const std::optional<std::u16string>& value);

// The referrer of a request that is the document's, as Blink's referrer string
// says it, and of one that has none.
// How many bytes of the bodies of a document's keepalive requests may be in
// flight at once. One more fails before it goes.
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_fetcher.h
inline constexpr size_t kKeepaliveInflightBytesQuota = 64 * 1024;

inline constexpr char kClientReferrer[] = "about:client";
inline constexpr char kNoReferrer[] = "";

// A request of a page's, once fetch() or a script element has checked it.
struct FetchRequestData {
  FetchRequestData();
  FetchRequestData(FetchRequestData&&);
  FetchRequestData& operator=(FetchRequestData&&);
  ~FetchRequestData();

  std::string method;
  // In UTF-8.
  std::string url;
  // The lines that the script set, each "name: value" and a line feed.
  std::string headers;
  std::optional<std::string> body;
  // Whether its body streams, as the FetchClient sends it through its
  // FetchController, from when the Session starts reading it.
  bool streams_body = false;
  // Whether a request to another origin needs a CORS preflight, whatever its
  // method and lines: mode cors-with-forced-preflight, for an XMLHttpRequest
  // whose upload has listeners.
  bool force_preflight = false;
  // Whether the client hears how the body goes, as an asynchronous
  // XMLHttpRequest's does whose upload a script has asked for.
  bool report_upload_progress = false;
  // The request's mode and credentials mode, if not those of its destination.
  std::optional<FetchMode> mode;
  std::optional<FetchCredentialsMode> credentials;
  // kClientReferrer, kNoReferrer, or a URL of the document's origin.
  std::string referrer = kClientReferrer;
  FetchReferrerPolicy referrer_policy = FetchReferrerPolicy::kDefault;
  // The priority, if not its destination's.
  std::optional<FetchPriority> priority;
  // Whether it outlives its document.
  bool keepalive = false;
  // A fetch()'s cache and redirect modes.
  FetchCacheMode cache_mode = FetchCacheMode::kDefault;
  FetchRedirectMode redirect_mode = FetchRedirectMode::kFollow;
  // The public keys of its integrity metadata (ExpectedPublicKeysOf()).
  std::vector<std::vector<uint8_t>> expected_public_keys;
  FetchDestination destination = FetchDestination::kEmpty;
  // Whether it fetches a module script, or what one imports, which the
  // Session sends as a module.
  bool is_module = false;
  // Whether it is navigator.sendBeacon()'s, which the Session sends as a
  // beacon, as Blink's request context BEACON says.
  bool is_beacon = false;
  // Whether it is a hyperlink's ping, which the Session sends as a ping, as
  // Blink's request context PING says, and whether it sends Ping-From.
  bool is_ping = false;
  bool ping_from = false;
  // Whether it is a link's preload as fetch, of destination "" and Blink's
  // request context SUBRESOURCE, not a fetch()'s FETCH, which the Session
  // sends as a fetch whose response's MIME type it sniffs, as Blink's
  // ResourceLoader asks the network service to for any request context but
  // FETCH.
  bool is_link_preload = false;
  // Whether it is fetchLater()'s, keepalive too, which the Session holds
  // until FetchController::SendDeferred(), its document goes or its Page
  // ends, and whose client hears nothing of its response.
  bool deferred = false;
  // Whether it blocks rendering, which its entry of the Performance Timeline
  // says.
  bool render_blocking = false;
  // The initiator type of its entry in the window's Performance Timeline,
  // which each request gets, as Blink's FetchInitiatorInfo names
  // what asks: an element's local name, "link", "css" or "other". Empty for
  // the kind's own, "script" for a script and "fetch" for anything else.
  std::u16string initiator_type;
  // Whether it gets no entry, as what a style sheet that the document may not
  // read asks for.
  bool no_resource_timing = false;
  // Whether the context's policies refused it before it went, as Blink's
  // ResourceFetcher makes a resource that has failed of such a request: its
  // client hears that it started and ended, and nothing goes.
  bool blocked = false;
  // What its redirects are held to beside its request context, as Blink's
  // ResourceLoader::WillFollowRedirect() takes them from the request's
  // options: its nonce, its integrity metadata and whether a parser inserted
  // it.
  std::u16string csp_nonce;
  IntegrityMetadataSet csp_integrity;
  ParserDisposition csp_parser_disposition = ParserDisposition::kParserInserted;
  // Whether a module worker's outside settings fetch it, whose policies are
  // its creator's: a module of the worker's top-level graph, whatever its
  // module type makes its destination.
  bool csp_outside_settings = false;
  // The policies of the worklet whose module a window's settings fetch, which
  // hold it in place of the window's own, or null.
  cppgc::Persistent<ContentSecurityPolicy> csp_of_worklet;
  // Whether a srcset or a picture element chose an image's URL, whose
  // request context is IMAGE_SET, which mixed content blocks.
  bool image_set = false;
  // Whether the Session upgrades its redirects to http: URLs, as
  // MixedContentChecker::UpgradeInsecureRequest() said.
  bool upgrade_if_insecure = false;
  // Whether its response's body goes to the page as a stream, as fetch()'s
  // does (ResourceRequest's UseStreamOnResponse()), which a stale
  // revalidation, whose request is a copy of it, then streams to no one: Blink
  // never sees it finish, so it adds an entry to the Performance Timeline only
  // if it fails.
  bool use_stream_on_response = false;
};

// What a redirect of a request is held to, which its fetcher keeps from its
// start (FetchRequestData's).
struct FetchRedirectChecks {
  FetchRedirectChecks();
  FetchRedirectChecks(FetchRedirectChecks&&);
  FetchRedirectChecks& operator=(FetchRedirectChecks&&);
  ~FetchRedirectChecks();

  ContentSecurityPolicy::RequestContext request_context =
      ContentSecurityPolicy::RequestContext::kSubresource;
  // The URL that the request started at.
  GURL url_before_redirects;
  std::u16string nonce;
  IntegrityMetadataSet integrity;
  ParserDisposition parser_disposition = ParserDisposition::kParserInserted;
  // Whether its fetch client settings are a module worker's outside
  // settings, whose policies are its creator's: the request of a module of
  // the worker's top-level graph.
  bool outside_settings = false;
  // The policies of a worklet, FetchRequestData's.
  cppgc::Persistent<ContentSecurityPolicy> csp_of_worklet;
};
FetchRedirectChecks RedirectChecksOf(const FetchRequestData& data);

// The policies that hold a request of `checks` that `context` makes: its own,
// or those of its outside settings, or of its worklet.
ContentSecurityPolicy* PoliciesOf(ExecutionContext& context,
                                  const FetchRedirectChecks& checks);

// ResourceLoader::WillFollowRedirect(): whether the policies of `context`, or
// of its outside settings, let a request of `checks` follow its redirect to
// `new_url`: the report-only ones first, which report nothing for an unused
// preload, and which see the URL with http: back if
// `insecure_scheme_was_upgraded` says that the Session upgraded it, then the
// enforced ones, as CanRequest() asks them with the redirect's info, and then
// mixed content, as CanRequest() does after them.
bool AllowsRedirect(ExecutionContext& context,
                    const FetchRedirectChecks& checks,
                    const GURL& new_url,
                    bool insecure_scheme_was_upgraded,
                    bool unused_preload);

// The request context of `data`, as Blink's ResourceRequest has it, which
// names the fetch directive that holds it, and that of a request of
// `destination` that is neither a beacon nor a ping.
ContentSecurityPolicy::RequestContext RequestContextOf(
    const FetchRequestData& data);
ContentSecurityPolicy::RequestContext RequestContextOf(
    FetchDestination destination);

// A response, after any redirects.
struct FetchResponseHead {
  FetchResponseHead();
  FetchResponseHead(const FetchResponseHead&);
  FetchResponseHead& operator=(const FetchResponseHead&);
  ~FetchResponseHead();

  int32_t status = 0;
  std::string status_text;
  // In UTF-8.
  std::string url;
  bool redirected = false;
  // Whether its tainting is cors, as the Session worked it out: a hop went to
  // another origin than the document's.
  bool cors = false;
  // Whether its tainting is opaque: a script's, of mode no-cors, whose hops
  // left the document's origin.
  bool opaque = false;
  // Each "name: value" and a line feed, without Set-Cookie.
  std::string headers;
  // An opaque response's padding, which the Cache API counts beside its size.
  int64_t padding = 0;
  // How long the body is, if that is known of it without a Content-Length, as
  // of a data: URL's.
  std::optional<uint64_t> expected_length;
  // The digests that its Unencoded-Digest line asserts of the decoded body,
  // SHA-256 or SHA-512, as the network service parses them.
  std::vector<IntegrityMetadata> unencoded_digests;
};

// ResourceResponse::ExpectedContentLength(): the bytes of a data: URL, and
// otherwise what Content-Length says, unless the body is decoded, of which
// URLRequestJob expects no size, or -1.
int64_t ExpectedContentLength(const FetchResponseHead& head);

// What a request can be told while it runs.
class FetchController {
 public:
  // The client has taken `bytes` more of the body, which lets the Session
  // send as many more.
  virtual void TookBody(size_t bytes) = 0;
  // Ends the request, and destroys its client before it returns, or, under a
  // call to the client, once that call has returned. So the client must touch
  // nothing of itself after calling it, and hears nothing more.
  virtual void Cancel() = 0;
  // Ends the request for its client as Cancel() does, as Blink's
  // ThreadableLoader::Cancel() ends a fetch() or an XMLHttpRequest: its
  // DispatchDidFail() makes the type of the resource's response an error, so
  // the request's entry in the Performance Timeline shows no status, content
  // type or coding. The resource, which has lost its last client, cancels its
  // loader only from a later task, so the entry waits for the Session's end:
  // one that the Session sent before the cancel reached it gives the entry the
  // sizes of the body, as ResourceLoader::DidFinishLoading() sets them before
  // it waits for the body to be read.
  virtual void FailAndCancel();
  // Ends the request for its client as Cancel() does, as Blink's
  // ImageResource::DecodeError() ends an image's load that still runs: its
  // ResourceLoader::DidFinishLoading() gives the length of the body that has
  // come as the encoded data's, the encoded body's and the decoded body's, so
  // the request's entry in the Performance Timeline counts that much of the
  // body, with the response's status, and then lets its URLLoader go. First,
  // as HandleLoaderFinish() then schedules it, a stale response whose stale
  // revalidation the network asked for has the client's
  // OnStaleRevalidationRequested().
  virtual void FinishAndCancel();
  // For a deferred request: has the Session send it now, and destroys the
  // client before it returns, as Cancel() does.
  virtual void SendDeferred() {}
  // Has the request, an image's, go on with `priority`, a higher one than it
  // has, as URLLoader::DidChangePriority() tells the network service.
  virtual void RaisePriority(FetchPriority priority) {}
  // Has the request's entry in the Performance Timeline count none of its
  // body, as that of a load that ResourceLoader::DidReceiveResponse() fails,
  // whose response never gets its body's length, even where all of the body
  // came first, as for a script whose head the streamer held.
  virtual void CountNoBodyInEntry() {}

  // For a body that streams: how many more bytes of it the Session takes now,
  // none until it starts reading the body. A request whose body does not
  // stream, such as one that a preload answers, takes none.
  virtual size_t BodyRoom() const;
  // Sends `bytes` of the body, at most BodyRoom().
  virtual void SendBody(std::string_view bytes) {}
  // Ends the body, which fails the request if `errored`.
  virtual void EndBody(bool errored) {}

 protected:
  virtual ~FetchController() = default;
};

// What sends the stale revalidation of a request, as Blink's
// ResourceFetcher::RevalidateStaleResource() does, from a later task, and runs
// `ended` once the revalidation has ended, as StaleRevalidationResourceClient
// hears it finish or fail, though only if it fails for one that Blink never
// sees finish, such as fetch()'s.
using StaleRevalidator = base::OnceCallback<void(base::OnceClosure ended)>;

// Hears how one request goes. The Fetcher owns it, and destroys it after its
// end or on Cancel().
class FetchClient {
 public:
  FetchClient();
  virtual ~FetchClient();

  // First, before anything else: what the client can tell the request.
  virtual void OnStarted(FetchController& controller) = 0;
  virtual void OnResponseStarted(const FetchResponseHead& head) = 0;
  // The next bytes of the body, which the client takes now or later through
  // TookBody().
  virtual void OnResponseBody(std::string bytes) = 0;
  // 0 when all of the body has come, and otherwise a net error, before or
  // after the response started.
  virtual void OnResponseEnded(int net_error) = 0;
  // For a request whose body streams: the Session takes more of it.
  virtual void OnBodyRoom() {}
  // For a deferred request: its document has gone, and the Session sends it
  // then, as FetchLaterManager::ContextDestroyed() processes each loader
  // before any script runs again.
  virtual void OnDocumentGone() {}
  // Whether the client ends with ERR_ABORTED once its document's frame goes
  // and stops its loading while the context still runs, as fetch() does when
  // Blink's Frame::Detach() stops the document's fetcher. Any other client
  // waits for the context to go.
  virtual bool EndsAsFrameGoes() const;
  // For an XMLHttpRequest with a body: `position` of its `size` bytes have
  // gone.
  virtual void OnUploadProgress(uint64_t position, uint64_t size) {}
  // The request follows a redirect to `new_url`, once this returns.
  virtual void OnRedirect(const GURL& new_url) {}
  // Whether it is a preload that nothing has used yet, as Blink's
  // Resource::IsUnusedPreload() says, whose redirects report no violation.
  virtual bool IsUnusedPreload() const;
  // For a request that allowed a stale response, as its response starts, just
  // before OnResponseStarted(): what sends its stale revalidation, which a
  // resource keeps for a later request that takes it once stale. The default
  // keeps it for OnStaleRevalidationRequested().
  virtual void OnStaleRevalidator(StaleRevalidator revalidator);
  // Once all of its body has come, just before OnResponseEnded(0), or under
  // FetchController::FinishAndCancel(), if the HTTP cache answered it, or a
  // redirect on its way, with a stale response and asks for its stale
  // revalidation. The default sends it then, as
  // ResourceFetcher::HandleLoaderFinish() schedules it.
  virtual void OnStaleRevalidationRequested();

 private:
  // What the default OnStaleRevalidator() keeps.
  StaleRevalidator stale_revalidator_;
};

class Fetcher {
 public:
  virtual void Fetch(FetchRequestData request,
                     std::unique_ptr<FetchClient> client) = 0;
  // The same for an XMLHttpRequest that is synchronous: this thread waits, and
  // runs nothing else, until the request has ended, or `timeout` has passed,
  // if it is not zero, which ends it with ERR_TIMED_OUT, or the thread's
  // worker ends, of which `client` does not hear.
  virtual void FetchSynchronously(FetchRequestData request,
                                  base::TimeDelta timeout,
                                  FetchClient& client) = 0;
  // Gives a request of the default cache mode the one that its context's
  // frame gives it, as FrameFetchContext::ResourceRequestCachePolicy() does.
  // Fetch() and FetchSynchronously() ask it, and ResourceFetcher asks it
  // before its scheduler may queue the request, as Blink's RequestResource()
  // does; a second ask changes nothing.
  virtual void TakeFrameCacheMode(FetchRequestData& request) const = 0;
  // Whether a response at `url`, after its redirects, has come whole, which a
  // later request may name as its referrer, as the Session allows it.
  virtual bool HasFinishedResponse(std::string_view url) const = 0;
  // Whether the server may see a new priority of a request that has gone to
  // `url`. HTTP/1.1 tells it of none.
  virtual bool MayShowPriority(const GURL& url) const = 0;

  // Blink's WebPrescientNetworking: hints that the document will soon want
  // `url`'s origin, which is HTTP or HTTPS, for the browser to resolve its
  // host's name, or to connect to it as well, with credentials if
  // `allow_credentials`.
  virtual void PrefetchDns(const GURL& url) = 0;
  virtual void Preconnect(const GURL& url, bool allow_credentials) = 0;

 protected:
  virtual ~Fetcher() = default;
};

}  // namespace mitto

#endif  // MITTO_DOM_FETCHER_H_
