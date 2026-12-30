// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/loader/document_loader.cc

#include "mitto/page/document_loader.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/http_refresh_scheduler.h"
#include "mitto/dom/page_reveal_event.h"
#include "mitto/dom/window.h"
#include "mitto/encoding/content_type.h"
#include "mitto/encoding/text_resource_decoder.h"
#include "mitto/encoding/text_resource_decoder_builder.h"
#include "mitto/header_rules.h"
#include "mitto/mime_types.h"
#include "mitto/page/favicon_loader.h"
#include "mitto/page/page_fetcher.h"
#include "mitto/page/page_frame.h"
#include "mitto/page/resource_timing.h"

namespace mitto {

DocumentLoader::DocumentLoader(PageRequests& requests,
                               PageFrame& frame,
                               uint64_t number)
    : requests_(requests), frame_(frame), number_(number) {}

DocumentLoader::DocumentLoader(PageRequests& requests, PageFrame& frame)
    : DocumentLoader(requests, frame, 0) {}

DocumentLoader::~DocumentLoader() {
  // The parser holds this as its client, so it stops for good first.
  waiting_body_.clear();
  if (parser_) {
    const cppgc::Persistent<DocumentParser> parser = parser_;
    parser->Detach();
  }
}

void DocumentLoader::StopLoading() {
  // The parser stops for good, and the body too, if it still comes.
  if (parser_) {
    const cppgc::Persistent<DocumentParser> parser = parser_;
    parser->Detach();
  }
  if (response_started_ && !body_ended_) {
    body_ended_ = true;
    if (!answered_by_page_) {
      requests_->Cancel(number_);
    }
  }
}

void DocumentLoader::TookBody(size_t size) {
  if (!answered_by_page_) {
    requests_->TookBody(number_, size);
  }
}

void DocumentLoader::OnAgentClusterRequest(const GURL& url,
                                           OriginAgentClusterValue requested) {
  // The response that starts, if one does, is at the same URL.
  url_ = url;
  agent_cluster_said_ = true;
  // The document commits with it, as the top-level frame has recorded it.
  origin_agent_cluster_ = requested;
}

bool DocumentLoader::HasCommittingOrigin(const url::Origin& origin) const {
  return agent_cluster_said_ && !response_started_ &&
         origin == url::Origin::Create(url_);
}

void DocumentLoader::OnIsolation(const PageIsolation& isolation) {
  isolation_ = isolation.isolation;
  embedder_policy_isolates_ =
      isolation.embedder_policy != PageEmbedderPolicy::kNone;
  coop_suppresses_openers_ =
      isolation.opener_policy == PageOpenerPolicy::kSameOrigin ||
      isolation.opener_policy == PageOpenerPolicy::kSameOriginPlusCoep;
  coop_swap_ = (isolation.flags & kIsolationCoopSwap) != 0;
}

void DocumentLoader::OnRestore() {
  frame_->RestoreDocument(*this);
}

bool DocumentLoader::ShouldWaitForBrowser() {
  return frame_->QueueResponse(number_);
}

void DocumentLoader::OnPermissionsPolicy(PagePermissionsPolicy policy) {
  policy_headers_ = std::move(policy.headers);
  expects_no_linked_resources_ = policy.expects_no_linked_resources;
}

void DocumentLoader::OnResponseStarted(const PageResponseStarted& response) {
  // Chrome's network service holds back a navigation's response whose MIME
  // type it sniffs until the first bytes of its body, or its end, have come,
  // and the browser commits it then, with them in the body's pipe, which the
  // document reads in the commit's task (NavigationBodyLoader::
  // StartLoadingBody()). The Session holds such a response back as long, and
  // sends what came right after it, so an XML document of one commits with
  // that, whose parser parses it at once, and no other task sees it empty.
  if (CommitsWithFirstPiece(response)) {
    waiting_start_ = response;
    // The browser picked the frame host as the response started, by the page
    // as it was then.
    picked_browsing_instance_ =
        frame_->PickBrowsingInstance(*this, GURL(response.url));
    return;
  }
  CommitResponse(response);
}

bool DocumentLoader::CommitsWithFirstPiece(
    const PageResponseStarted& response) const {
  // ShouldSniffContent() of the Session, for the MIME types of XML that
  // net::ShouldSniffMimeType() sniffs, as servers send them for XHTML and
  // feeds, of an HTTP or HTTPS URL, unless the first value of
  // X-Content-Type-Options is nosniff. A data: or blob: URL is not sniffed.
  // Upstream: net/base/mime_sniffer.cc
  if (answered_by_page_ || !GURL(response.url).SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  // The type that the Session sniffed, which it sends only for a response that
  // it held back: one of XML, such as text/xml for a response of no type that
  // starts with <?xml, commits with what came first.
  if (!response.sniffed_mime_type.empty()) {
    const DocumentKind kind = DocumentKindOf(response.sniffed_mime_type);
    return kind == DocumentKind::kXhtml || kind == DocumentKind::kSvg ||
           kind == DocumentKind::kXml;
  }
  const std::string mime_type =
      GetMimeTypeAndCharset(HeaderField(response.headers, "content-type"))
          .mime_type;
  if (mime_type != "text/xml" && mime_type != "application/xml") {
    return false;
  }
  const std::string options =
      HeaderField(response.headers, "x-content-type-options");
  return !base::EqualsCaseInsensitiveASCII(
      base::TrimWhitespaceASCII(
          std::string_view(options).substr(0, options.find(',')),
          base::TRIM_ALL),
      "nosniff");
}

bool DocumentLoader::CommitWaitingResponse() {
  const PageResponseStarted response = *std::move(waiting_start_);
  waiting_start_.reset();
  CommitResponse(response);
  // The frame may have gone as its old document unloaded, which lets the
  // request go, and this from a later task.
  return document_.Get() != nullptr;
}

void DocumentLoader::CommitResponse(const PageResponseStarted& response) {
  const v8::Context::Scope context_scope(frame_->context());
  response_started_ = true;
  // A restart for a critical client hint counts as one, as Chrome's
  // NavigationRequest takes it.
  redirected_ = response.redirected || response.restarted_for_critical_ch;
  status_ = response.status;
  posted_ = response.posted;
  // DocumentLoader::CommitNavigation() registers the sticky
  // kMainResourceHasCacheControlNoStore for such a response.
  no_store_ = CacheControlContainsNoStore(
      HeaderField(response.headers, "cache-control"));
  // The document of the response takes the place of the frame's, in a
  // context of its own, once the old one has unloaded, as Blink makes a new
  // window for a tab's first navigation, whose about:blank has an opaque
  // origin, and for each later one.
  url_ = GURL(response.url);
  const MimeTypeAndCharset content_type =
      GetMimeTypeAndCharset(HeaderField(response.headers, "content-type"));
  // The type that the network service sniffed, which the response's head
  // gives in place of the Content-Type line's, as it does a document of
  // */* that holds text the type text/plain.
  std::string mime_type =
      !response.sniffed_mime_type.empty() ? response.sniffed_mime_type
      : content_type.mime_type.empty()    ? "text/html"
                                          : content_type.mime_type;
  // URLLoader::StartReading(): Chrome's network service gives a feed's
  // response as text/plain, which a data: URL's, which the browser answers
  // itself, does not go through, nor a type that DidRead() sniffed.
  if (!answered_by_page_ && response.sniffed_mime_type.empty() &&
      (mime_type == "application/rss+xml" ||
       mime_type == "application/atom+xml")) {
    mime_type = "text/plain";
  }
  // DocumentLoader::CreateCSP(): the Content-Security-Policies of the policy
  // container that the browser gives the document as it commits, those of
  // the initiator's for a local URL's document, which a Page answers, and
  // otherwise those that the network service parsed from the response's
  // header lines, 'self' being the response's origin, which the frame gives
  // the document as it shows it.
  if (!answered_by_page_) {
    network::AddContentSecurityPolicyFromHeaders(response.headers, url_,
                                                 content_security_policies_);
  }
  // NavigationRequest::CheckCSPEmbeddedEnforcement(), which the Session held
  // the response to: the document enforces the policy that its frame's parent
  // requires of it where it lets the parent, a local URL's after those that
  // it inherits, and another's, whose Allow-CSP-From names the parent's
  // origin or *, before its own, as NavigationPolicyContainerBuilder adds
  // them. The required policy's 'self' is the parent's origin or the
  // response's.
  if (required_csp_) {
    const std::string allow_csp_from =
        answered_by_page_ ? std::string()
                          : HeaderField(response.headers, "allow-csp-from");
    const std::optional<network::OriginOrWildcardHeaderValue> parsed =
        network::ParseAllowCSPFromHeader(
            allow_csp_from.empty()
                ? std::nullopt
                : std::optional<std::string>(allow_csp_from));
    if (network::AllowsBlanketEnforcementOfRequiredCSP(
            frame_->ParentOrigin(), url_, parsed ? &*parsed : nullptr,
            *required_csp_)) {
      if (url_.SchemeIsLocal()) {
        content_security_policies_.push_back(*required_csp_);
      } else {
        content_security_policies_.insert(content_security_policies_.begin(),
                                          *required_csp_);
      }
    }
  }
  const DocumentKind document_kind = DocumentKindOf(mime_type);
  // An XML, XHTML or SVG response makes an XMLDocument of its MIME type, as
  // Blink's DocumentInit does, which the XML parser reads.
  const bool xml = document_kind == DocumentKind::kXhtml ||
                   document_kind == DocumentKind::kSvg ||
                   document_kind == DocumentKind::kXml;
  // The document takes what it has of them.
  const PermissionsPolicyHeaders policy_headers = std::move(policy_headers_);
  // The frame's start of the navigation, or else the response's, on the
  // Session's base::TimeTicks, which the Page's clock shares.
  Document* const document = frame_->CommitNavigation(
      *this, url_,
      navigation_start_.is_null()
          ? base::TimeTicks() + base::Microseconds(response.navigation_start)
          : navigation_start_,
      response.connection, isolation_, policy_headers, origin_agent_cluster_,
      xml ? std::optional<std::u16string>(base::UTF8ToUTF16(mime_type))
          : std::nullopt);
  // The frame went as its old document unloaded, and this goes from a later
  // task.
  if (!document) {
    return;
  }
  document_ = document;
  document_id_ = document_->DefaultView()->DocumentId();
  document_->SetEmbedderPolicyIsolates(embedder_policy_isolates_);
  document_->SetCoopSuppressesOpeners(coop_suppresses_openers_);
  document_->SetExpectsNoLinkedResources(expects_no_linked_resources_);
  // The Referer that the navigation's last hop sent, as //net kept it through
  // its redirects.
  document_->SetReferrer(base::UTF8ToUTF16(response.referrer));
  // What DocumentLoader::CommitNavigation() takes from the navigation's
  // timings and response, for the window's Performance Timeline and
  // window.chrome. A restart for Critical-CH is a redirect to where the
  // navigation started, after which the fetch starts again.
  timing_ = &frame_->document_load_timing();
  DocumentLoadTiming& timing = *timing_;
  timing.has_response = true;
  timing.redirect_count = static_cast<uint16_t>(
      response.redirect_count + (response.restarted_for_critical_ch ? 1 : 0));
  timing.has_cross_origin_redirect = response.cross_origin_redirect;
  timing.fetch_start = TicksOf(response.timing.request_start);
  if (timing.redirect_count > 0) {
    timing.redirect_start = TicksOf(response.first_request_start);
    timing.redirect_end = timing.fetch_start;
  }
  timing.critical_ch_restart = TicksOf(response.critical_ch_restart);
  // CreateNavigationTimingInstance(): no start time, the document's URL, and
  // a response that always passes the TAO check, whose cache state the bytes
  // that had come with its headers decide, but for one that the Page answered
  // itself, which is from no cache.
  PageResponseStarted navigation_response = response;
  navigation_response.timing_allow_passed = true;
  timing.navigation = CreateResourceTimingInfo(
      base::TimeTicks(), base::UTF8ToUTF16(response.url), &navigation_response,
      base::TimeTicks::Now());
  timing.navigation.cache_state =
      response.validated ? CacheState::kValidated
      : response.received_bytes == 0 && !answered_by_page_ ? CacheState::kLocal
                                                           : CacheState::kNone;
  timing.connection_info = response.connection_info;
  timing.alpn_negotiated_protocol = response.alpn_negotiated_protocol;
  timing.was_fetched_via_spdy = response.was_fetched_via_spdy;
  timing.was_alpn_negotiated = response.was_alpn_negotiated;
  document_->SetLoadTiming(timing_);
  // Blink's Document::lastModifiedTime(): the response's Last-Modified, where
  // it parses.
  const std::string last_modified =
      HeaderField(response.headers, "last-modified");
  base::Time last_modified_time;
  if (!last_modified.empty() &&
      base::Time::FromString(last_modified.c_str(), &last_modified_time)) {
    document_->SetLastModified(last_modified_time);
  }
  // The decoder that DocumentLoader makes at commit, for a top-level
  // document of a browser in the Persona's locale. A response with no MIME
  // type is HTML here, as the parser reads it, where Chrome's network service
  // sniffs one.
  // A frame's takes its parent's encoding as its default where the parent's
  // window can reach its own, of its origin and agent cluster, and as the
  // detector's hint where the parent's detector found it, as Blink's
  // BuildTextResourceDecoder() does with a local parent alone.
  std::optional<ParentFrameEncoding> parent_encoding;
  if (const Frame* const parent = frame_->Parent()) {
    const Window* const parent_window = parent->DomWindow();
    if (parent_window && parent_window->HasDocument() &&
        Window::CanAccess(*parent_window, *document_->DefaultView())) {
      const Document& parent_document = parent_window->GetDocument();
      parent_encoding = ParentFrameEncoding{
          base::UTF16ToUTF8(parent_document.CharacterSet()),
          parent_document.EncodingWasDetectedHeuristically()};
    }
  }
  decoder_ =
      BuildTextResourceDecoder(url_, mime_type, content_type.charset,
                               document_->DefaultView()->Start().locale,
                               parent_encoding ? &*parent_encoding : nullptr);
  document_->SetDidDispatchLoadEvent(base::BindRepeating(
      &DocumentLoader::DidDispatchLoadEvent, weak_factory_.GetWeakPtr()));
  // The top-level document tells the browser of its icons as they change, as
  // a frame's has no favicon, and the browser's favicon driver starts over.
  if (!frame_->Parent()) {
    DidCommitNavigation(*document_);
    document_->SetUpdateFaviconURL(base::BindRepeating(
        [](const cppgc::WeakPersistent<Document>& document) {
          if (document) {
            UpdateFaviconURL(*document);
          }
        },
        cppgc::WeakPersistent<Document>(document_.Get())));
  }
  // DocumentInit::CreateDocument(): the kind of document of the MIME type,
  // whose contentType it is. A text, JSON, image or media document stays in
  // no-quirks mode.
  DocumentParser::Kind parser_kind = DocumentParser::Kind::kHtml;
  switch (document_kind) {
    case DocumentKind::kXhtml:
    case DocumentKind::kSvg:
    case DocumentKind::kXml:
      // Its XMLDocument has the XML parser (Document::ImplicitOpen()).
      break;
    case DocumentKind::kHtml:
      document_->SetContentType(base::UTF8ToUTF16(mime_type));
      break;
    case DocumentKind::kText:
      parser_kind = DocumentParser::Kind::kText;
      break;
    case DocumentKind::kJson:
      parser_kind = DocumentParser::Kind::kJson;
      break;
    case DocumentKind::kImage:
      parser_kind = DocumentParser::Kind::kImage;
      break;
    case DocumentKind::kMedia:
      parser_kind = DocumentParser::Kind::kMedia;
      break;
  }
  if (parser_kind != DocumentParser::Kind::kHtml) {
    document_->SetContentType(base::UTF8ToUTF16(mime_type));
    document_->SetCompatibilityMode(Document::CompatibilityMode::kNoQuirks);
    document_->LockCompatibilityMode();
  }
  // Document::OpenForNavigation(), with the document loading.
  parser_ = &document_->OpenForNavigation(*this, parser_kind);
  if (parser_kind == DocumentParser::Kind::kImage) {
    parser_->SetImageUnencodedDigests(UnencodedDigestsOf(response));
  }
  // DocumentLoader::DidCommitNavigation(): the first language of the
  // response's Content-Language, without HTML spaces. A header's value is
  // Latin-1.
  const std::string content_language =
      HeaderField(response.headers, "content-language");
  const std::string_view first_language = base::TrimString(
      std::string_view(content_language).substr(0, content_language.find(',')),
      " \t\n\f\r", base::TRIM_ALL);
  if (!first_language.empty()) {
    std::u16string latin1;
    latin1.reserve(first_language.size());
    for (const char c : first_language) {
      latin1.push_back(static_cast<unsigned char>(c));
    }
    document_->SetContentLanguage(std::move(latin1));
  }
  // The response's Referrer-Policy, which the browser's policy container
  // gives the document as it commits, or else the initiator's for a local
  // URL's document.
  if (inherited_referrer_policy_ != FetchReferrerPolicy::kDefault) {
    document_->SetReferrerPolicy(inherited_referrer_policy_);
  }
  const std::string referrer_policy =
      HeaderField(response.headers, "referrer-policy");
  if (!referrer_policy.empty()) {
    document_->ParseAndSetReferrerPolicy(
        base::UTF8ToUTF16(referrer_policy),
        Document::ReferrerPolicySource::kHttpHeader);
  }
  // DocumentLoader::CreateParserPostCommit(): the response's Refresh, before
  // anything of the body. A header's value is Latin-1.
  const std::string refresh = HeaderField(response.headers, "refresh");
  if (!refresh.empty()) {
    std::u16string latin1;
    latin1.reserve(refresh.size());
    for (const char c : refresh) {
      latin1.push_back(static_cast<unsigned char>(c));
    }
    document_->GetHttpRefreshScheduler().MaybeHandle(
        latin1, HttpRefreshScheduler::Source::kHeader);
  }
  // Document::EnqueuePageRevealEvent(): pagereveal at the window, at the
  // first rendering opportunity, before that frame's callbacks, which comes
  // once the document is ready to render: as the parser inserts its body.
  Window& window = *document_->DefaultView();
  window.DeferLifecycleUpdates();
  window.EnqueueAnimationFrameEvent(window, *PageRevealEvent::CreateTrusted());
}

void DocumentLoader::AppendDecoded(std::u16string text) {
  // The document's encoding is the decoder's after each piece, as
  // DecodedDataDocumentParser::UpdateDocument() sets it.
  document_->SetEncoding(decoder_->encoding(),
                         decoder_->EncodingWasDetectedHeuristically(),
                         decoder_->saw_error());
  parser_->AppendData(text);
}

void DocumentLoader::OnResponseBody(std::string bytes) {
  // A response that waits commits with the first of what follows it.
  if (waiting_start_ && !CommitWaitingResponse()) {
    return;
  }
  const v8::Context::Scope context_scope(frame_->context());
  body_bytes_ += bytes.size();
  if (!parser_) {
    // What comes once the parser has stopped for good goes unread.
    TookBody(bytes.size());
    return;
  }
  waiting_body_.push_back(std::move(bytes));
  parser_->DidReceiveData();
}

void DocumentLoader::OnResponseTotals(const PageResponseEnded& ended) {
  if (waiting_start_ && !CommitWaitingResponse()) {
    return;
  }
  const v8::Context::Scope context_scope(frame_->context());
  // WindowPerformance::OnBodyLoadFinished() and FinishedLoading(): the body's
  // sizes, which the navigation's entry shows, and when it ended.
  if (!timing_) {
    return;
  }
  timing_->navigation.encoded_body_size =
      static_cast<uint64_t>(ended.encoded_body_size);
  timing_->navigation.decoded_body_size = body_bytes_;
  timing_->response_end = ended.completion_time != 0
                              ? TicksOf(ended.completion_time)
                              : base::TimeTicks::Now();
}

void DocumentLoader::OnResponseEnded(int net_error) {
  if (waiting_start_ && !CommitWaitingResponse()) {
    return;
  }
  const v8::Context::Scope context_scope(frame_->context());
  if (!response_started_) {
    // No document: a 204, a download, a failure, or another navigation that
    // took its place. The frame lets this go.
    frame_->NavigationEndedWithoutDocument(*this, net_error);
    return;
  }
  // After a response, a body that stops short still makes a document of what
  // came, as in Chrome: HTMLDocumentParser::Finish().
  body_ended_ = true;
  if (parser_) {
    const cppgc::Persistent<DocumentParser> parser = parser_;
    parser->Finish();
  }
}

bool DocumentLoader::FeedParser() {
  if (!waiting_body_.empty()) {
    const std::string bytes = std::move(waiting_body_.front());
    waiting_body_.pop_front();
    // The Session hears that the piece is taken before anything the parser,
    // or its preload scanner, asks for from it.
    TookBody(bytes.size());
    if (!bytes.empty()) {
      parser_->AppendBytes(bytes);
    }
    // Starting the tree may have stopped the parser.
    if (parser_) {
      AppendDecoded(decoder_->Decode(base::as_byte_span(bytes)));
    }
    return true;
  }
  if (body_ended_ && !data_finished_) {
    data_finished_ = true;
    AppendDecoded(decoder_->Flush());
    parser_->FinishData();
    return true;
  }
  return false;
}

void DocumentLoader::ParserDetached() {
  parser_ = nullptr;
  // What waits of the body goes unread.
  for (const std::string& bytes : waiting_body_) {
    TookBody(bytes.size());
  }
  waiting_body_.clear();
}

void DocumentLoader::DidDispatchLoadEvent() {
  // A frame whose element a load listener removed has had its document
  // forgotten, and the Session hears no more of it.
  requests_->SendLoaded(document_id_);
  // The top-level document tells the browser of its icons once its load
  // event is done, and a frame's document has none.
  if (!favicon_fetched_ && document_ && !frame_->Parent()) {
    favicon_fetched_ = true;
    DidFinishLoad(*document_);
  }
}

}  // namespace mitto
