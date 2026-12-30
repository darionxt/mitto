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
// Loads a document of the Page from the response of a navigation, the one
// that its Session makes when the Page opens or one that its document starts,
// on the Page program's main thread: a new context for it, which the Page's
// frame makes once the old document has unloaded (page_frame.h), and the
// document's parser (document_parser.h), which this feeds the body as the
// parser takes it, decoded with the encoding that Chrome works out for it
// (text_resource_decoder_builder.h). What arrives waits until the parser
// takes it, and the Session has no credit for it until then. A navigation
// that the document starts while it loads stops the parser, and no load
// event fires. An XML document of a response whose MIME type Chrome sniffs
// commits with the first piece of the body, or its end, as Chrome commits it.
//
// Upstream: third_party/blink/renderer/core/loader/document_loader.cc

#ifndef MITTO_PAGE_DOCUMENT_LOADER_H_
#define MITTO_PAGE_DOCUMENT_LOADER_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "mitto/content_security_policy.h"
#include "mitto/dom/document_parser.h"
#include "mitto/dom/fetcher.h"
#include "mitto/page/page_requests.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class Document;
class DocumentLoadTiming;
class PageFrame;
class TextResourceDecoder;

class DocumentLoader final : public PageRequests::Client,
                             public DocumentParser::Client {
 public:
  // Loads the response of navigation `number` into a document of `frame`.
  // What the Session sends of it runs in the frame's current window's context.
  DocumentLoader(PageRequests& requests, PageFrame& frame, uint64_t number);
  // The same for a navigation that the frame starts, whose number comes once
  // it has started: SetNumber().
  DocumentLoader(PageRequests& requests, PageFrame& frame);

  DocumentLoader(const DocumentLoader&) = delete;
  DocumentLoader& operator=(const DocumentLoader&) = delete;

  ~DocumentLoader() override;

  uint64_t number() const { return number_; }
  // Whether the navigation's response came after a redirect, which its
  // frame's commit reads.
  bool redirected() const { return redirected_; }
  // The response's status, and whether its Cache-Control says no-store, which
  // the back/forward cache reads when the document is left, as Chrome's
  // RenderFrameHost keeps them of its last navigation.
  int32_t status() const { return status_; }
  bool no_store() const { return no_store_; }
  // Whether the navigation's last hop was a POST, as the Session says, which
  // the document's loader keeps the form's POST for, as Blink's DocumentLoader
  // takes its http_method_ from the browser.
  bool posted() const { return posted_; }
  // Whether the Session said that the response takes the window into a
  // browsing context group of its own for its COOP, which the frame's pick of
  // a browsing instance and its commit read, as Chrome's
  // BrowsingContextGroupSwap::kCoopSwap.
  bool coop_swap() const { return coop_swap_; }
  void SetNumber(uint64_t number) { number_ = number; }
  // The navigation's start, as the frame took it when it began the
  // navigation, before the Session heard of it, as RenderFrameImpl takes the
  // navigation_start of its CommonNavigationParams. The response's, the
  // Session's request's start, is later, and goes for a navigation that the
  // Session starts, which gives none here.
  void SetNavigationStart(base::TimeTicks start) { navigation_start_ = start; }
  // Makes this the loader of a response that the Page answers itself, a
  // data: URL's, of which the Session hears nothing: no credit and no cancel.
  void AnswerByPage() { answered_by_page_ = true; }
  // The referrer policy of a local URL's document, which it takes from the
  // initiator's policy container, as Chrome's browser gives it, unless its
  // response says otherwise.
  void SetInheritedReferrerPolicy(FetchReferrerPolicy policy) {
    inherited_referrer_policy_ = policy;
  }
  // Whether the document's embedder policy is compatible with cross-origin
  // isolation, for a local URL's document, which takes its initiator's.
  void SetEmbedderPolicyIsolates(bool isolates) {
    embedder_policy_isolates_ = isolates;
  }
  // For a top-level blob: URL's document: whether its initiator's
  // Cross-Origin-Opener-Policy, which it takes, suppresses openers.
  void SetCoopSuppressesOpeners(bool suppresses) {
    coop_suppresses_openers_ = suppresses;
  }
  // For a data: URL's document: whether its initiator's document isolation
  // policy, which it takes, isolates it, as no Session says of it.
  void SetIsolatedByDocumentPolicy(bool isolated) {
    isolation_ = isolated ? PageCrossOriginIsolation::kDocumentIsolationPolicy
                          : PageCrossOriginIsolation::kNone;
  }
  // The Content-Security-Policies of the initiator's policy container, which
  // a local URL's document takes in place of its response's.
  void SetInheritedContentSecurityPolicies(
      std::vector<network::ContentSecurityPolicy> policies) {
    content_security_policies_ = std::move(policies);
  }
  // The policies that the document takes as it commits, which its frame gives
  // it once it shows it, as Blink's DocumentLoader::CreateCSP() makes them
  // before the window binds them.
  const std::vector<network::ContentSecurityPolicy>& content_security_policies()
      const {
    return content_security_policies_;
  }
  std::vector<network::ContentSecurityPolicy> TakeContentSecurityPolicies() {
    return std::move(content_security_policies_);
  }
  // The policy that CSP Embedded Enforcement requires the document of a
  // frame's navigation to enforce, as the navigation started, which the
  // Session held its response to, and which the document keeps as it
  // commits.
  void SetRequiredCsp(std::optional<network::ContentSecurityPolicy> policy) {
    required_csp_ = std::move(policy);
  }
  std::optional<network::ContentSecurityPolicy> TakeRequiredCsp() {
    return std::move(required_csp_);
  }
  bool answered_by_page() const { return answered_by_page_; }
  // The URL of the navigation's final response, after any redirects, which
  // the Session names in its agent cluster request, or an empty one before
  // that, as for a navigation that fails before a response.
  const GURL& final_response_url() const { return url_; }
  // NavigationRequest::HasCommittingOrigin(): whether the navigation has
  // reached its response, which has yet to commit, at a URL of `origin`, as
  // Chrome's browser counts one from WILL_PROCESS_RESPONSE on: from the
  // Session's agent cluster request of it until its document commits, or the
  // navigation ends without one, which lets this go.
  bool HasCommittingOrigin(const url::Origin& origin) const;
  // Whether the response has started and waits for the first piece of its
  // body to commit with, as Chrome's browser has picked its frame host.
  bool response_waits() const { return waiting_start_.has_value(); }
  // The browsing instance of that frame host, which the frame picked as the
  // response started, none for a new one.
  std::optional<uint64_t> picked_browsing_instance() const {
    return picked_browsing_instance_;
  }
  base::WeakPtr<DocumentLoader> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }
  // DocumentLoader::StopLoading(), once another document takes the place of
  // this one's: the parser stops, and so does the body, if it still comes.
  void StopLoading();

  // PageRequests::Client, for the navigation:
  void OnAgentClusterRequest(const GURL& url,
                             OriginAgentClusterValue requested) override;
  void OnIsolation(const PageIsolation& isolation) override;
  void OnPermissionsPolicy(PagePermissionsPolicy policy) override;
  void OnResponseStarted(const PageResponseStarted& response) override;
  void OnResponseBody(std::string bytes) override;
  void OnResponseTotals(const PageResponseEnded& ended) override;
  // A navigation that ends with no response tells the frame, which lets this
  // go: nothing may come after it.
  void OnResponseEnded(int net_error) override;
  // A traversal's restore of a document that the back/forward cache keeps,
  // which the frame takes in place of a response, and which lets this go.
  void OnRestore() override;
  bool ShouldWaitForBrowser() override;

  // DocumentParser::Client:
  bool FeedParser() override;
  void ParserDetached() override;

 private:
  // Whether the response's document commits with the first piece of the body
  // or its end, which the Session sends right after it: an XML document of a
  // response that the Session held back until then, as Chrome sniffs its type.
  bool CommitsWithFirstPiece(const PageResponseStarted& response) const;
  // Commits the response that waits. Returns whether its document committed,
  // which it does not once the frame has gone as its old document unloaded.
  bool CommitWaitingResponse();
  // The document of the response takes the frame's place.
  void CommitResponse(const PageResponseStarted& response);
  // Gives the parser what the decoder decoded, after the document has taken
  // the decoder's encoding.
  void AppendDecoded(std::u16string text);
  // Tells the Session that the window's load event has been dispatched.
  void DidDispatchLoadEvent();
  // Tells the Session that the parser has taken `size` bytes of the body.
  void TookBody(size_t size);

  const raw_ref<PageRequests> requests_;
  const raw_ref<PageFrame> frame_;
  uint64_t number_;
  base::TimeTicks navigation_start_;
  bool answered_by_page_ = false;
  FetchReferrerPolicy inherited_referrer_policy_ =
      FetchReferrerPolicy::kDefault;
  // The initiator's, or the response's once it starts.
  std::vector<network::ContentSecurityPolicy> content_security_policies_;
  std::optional<network::ContentSecurityPolicy> required_csp_;
  bool response_started_ = false;
  // Whether the Session's agent cluster request of the navigation has come.
  bool agent_cluster_said_ = false;
  // The start of a response whose document commits with what follows it.
  std::optional<PageResponseStarted> waiting_start_;
  std::optional<uint64_t> picked_browsing_instance_;
  // Whether the response came after a redirect.
  bool redirected_ = false;
  int32_t status_ = 0;
  bool no_store_ = false;
  bool posted_ = false;
  // Whether the document of the response is cross-origin isolated, which
  // its window's agent is, as Blink's agent cluster key from the browser
  // says, and whether by its page's agent cluster or its own document
  // isolation policy.
  PageCrossOriginIsolation isolation_ = PageCrossOriginIsolation::kNone;
  // What its final response asks of its agent cluster, as the Session parsed
  // its Origin-Agent-Cluster header, and nothing for one that the Page
  // answers.
  OriginAgentClusterValue origin_agent_cluster_ =
      OriginAgentClusterValue::kAbsent;
  PermissionsPolicyHeaders policy_headers_;
  bool expects_no_linked_resources_ = false;
  // Whether its embedder policy is compatible with cross-origin isolation.
  bool embedder_policy_isolates_ = false;
  // Whether the response's COOP, a top-level document's, is "same-origin",
  // with COEP or not (Document::CoopSuppressesOpeners()), and whether it, or a
  // response before it, takes the window into a browsing context group of its
  // own, as the Session said with message 300.
  bool coop_suppresses_openers_ = false;
  bool coop_swap_ = false;

  GURL url_;
  cppgc::Persistent<Document> document_;
  // The ID by which the Page names the document to its Session.
  uint64_t document_id_ = 0;
  // How the document loads, which its window's Performance Timeline reads.
  cppgc::Persistent<DocumentLoadTiming> timing_;
  // How many bytes of the body have come, as decoded as the Page gets them.
  uint64_t body_bytes_ = 0;
  // The document's parser, until it stops for good, as when the document has
  // loaded or document.open() has replaced it.
  cppgc::Persistent<DocumentParser> parser_;
  // Decodes the body as Blink's TextResourceDecoder does, with the encoding
  // that the response, the document or Chrome's detector gives.
  std::unique_ptr<TextResourceDecoder> decoder_;
  // Pieces of the body that have arrived and wait for the parser.
  base::circular_deque<std::string> waiting_body_;
  bool body_ended_ = false;
  // Whether the parser has had all of the body.
  bool data_finished_ = false;
  // Whether the document's load event has led to a favicon fetch.
  bool favicon_fetched_ = false;
  base::WeakPtrFactory<DocumentLoader> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_DOCUMENT_LOADER_H_
