// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_anchor_element.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_anchor_element.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/create_window.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/event.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/navigation_policy.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/window.h"
#include "mitto/header_rules.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

HTMLAnchorElementBase::HTMLAnchorElementBase(Document& document,
                                             const std::u16string& local_name)
    : HTMLElement(document, local_name) {}

ResolvedURL HTMLAnchorElementBase::Url() const {
  const std::u16string* href = FindAttribute(u"href");
  if (!href) {
    return ResolvedURL();
  }
  // Blink's Href() resolves it with the document's CompleteURL(), which
  // encodes the query in the document's encoding. A URL that does not resolve
  // is none, as Blink's Url() has it.
  const GURL url = GetDocument().CompleteUrl(StripHTMLSpaces(*href));
  if (!url.is_valid()) {
    return ResolvedURL();
  }
  return ResolvedURL(base::UTF8ToUTF16(url.spec()));
}

void HTMLAnchorElementBase::SetUrl(const ResolvedURL& url) {
  SetAttributeWithoutValidation(u"href", url.GetString());
}

std::u16string HTMLAnchorElementBase::Input() const {
  const std::u16string* href = FindAttribute(u"href");
  return href ? *href : std::u16string();
}

void HTMLAnchorElementBase::SetHref(const std::u16string& value) {
  SetAttributeWithoutValidation(u"href", value);
}

void HTMLAnchorElementBase::AttributeChanged(const QualifiedName& name,
                                             const std::u16string* old_value,
                                             const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri && name.local_name == u"name") {
    ProcessElementRenderBlocking(new_value);
  }
  // A link without its href can't have the focus, unless its tabindex says
  // so, which the style tells.
  if (!name.namespace_uri && name.local_name == u"href" &&
      !pseudo_class_state::IsLink(*this) &&
      AdjustedFocusedElementInTreeScope() == this) {
    GetDocument().UpdateStyleAndLayoutTree();
    GetDocument().ClearFocusedElementIfNeeded();
  }
}

Node::InsertionNotificationRequest HTMLAnchorElementBase::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLElement::InsertedInto(insertion_point);
  if (GetDocument().HasPendingExpectLinkElements()) {
    if (const std::u16string* found = FindAttribute(u"name")) {
      const std::u16string name = *found;
      ProcessElementRenderBlocking(&name);
    }
  }
  return request;
}

// HTMLAnchorElementBase::FinishParsingChildren()'s own step.
void HTMLAnchorElementBase::AfterFinishParsingChildren() {
  if (!GetDocument().HasPendingExpectLinkElements()) {
    return;
  }
  const std::u16string* const found = FindAttribute(u"name");
  GetDocument().GetRenderBlockingResourceManager()->RemovePendingParsingElement(
      found ? *found : std::u16string(), *this);
}

bool HTMLAnchorElementBase::Draggable() const {
  const std::u16string* value = FindAttribute(u"draggable");
  if (value && base::EqualsCaseInsensitiveASCII(*value, u"true")) {
    return true;
  }
  if (value && base::EqualsCaseInsensitiveASCII(*value, u"false")) {
    return false;
  }
  return FindAttribute(u"href");
}

int32_t HTMLAnchorElementBase::DefaultTabIndex() const {
  return 0;
}

bool HTMLAnchorElementBase::IsInteractiveContent() const {
  // IsLink().
  return FindAttribute(u"href");
}

bool HTMLAnchorElementBase::HasActivationBehavior() const {
  return FindAttribute(u"href");
}

void HTMLAnchorElementBase::RunActivationBehaviorBeforeDOMActivate(
    Event& event,
    EventDispatchHandlingState* state) {
  if (!CleanUpActivationBehaviorEnabled()) {
    return;
  }
  if (event.DefaultPrevented() || event.DefaultHandled()) {
    return;
  }
  if (IsLinkClick(event)) {
    HandleClick(event);
  }
}

void HTMLAnchorElementBase::DefaultEventHandler(Event& event) {
  if (IsFocused() && KeyboardEvent::IsEnterKeyKeydownEvent(event) &&
      IsLiveLink()) {
    event.SetDefaultHandled();
    DispatchSimulatedClick(event);
    return;
  }
  // An auxclick has no activation behaviour, so it comes this way either way.
  if ((!CleanUpActivationBehaviorEnabled() || event.Type() == u"auxclick") &&
      IsLinkClick(event)) {
    HandleClick(event);
    return;
  }
  HTMLElement::DefaultEventHandler(event);
}

bool HTMLAnchorElementBase::IsLinkClick(const Event& event) const {
  // AnchorElementUtils::IsLinkClick() and IsLiveLink(): a click of the left or
  // the middle button at a link that can be followed.
  if (!MouseEvent::IsLinkClick(event) || !FindAttribute(u"href")) {
    return false;
  }
  // Blink has the styles of its last frame here, where a Page may have none.
  const Window* const window = GetDocument().DefaultView();
  if (IsConnected() && window && window->HadFrameSinceStyleChange()) {
    GetDocument().UpdateStyleAndLayoutTree();
  }
  return IsLiveLink();
}

bool HTMLAnchorElementBase::IsLiveLink() const {
  return FindAttribute(u"href") && !IsEditable(*this);
}

void HTMLAnchorElementBase::SetActive(bool active) {
  if (active && IsEditable(*this)) {
    return;
  }
  HTMLElement::SetActive(active);
}

namespace {

// Document::BaseTarget(): the target of the first base element that has one,
// in tree order.
const std::u16string* BaseTarget(Document& document) {
  for (Node* node = document.FirstChild(); node;
       node = node->NextInTree(&document)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    if (element->HasHTMLTagName(u"base")) {
      if (const std::u16string* target = element->FindAttribute(u"target")) {
        return target;
      }
    }
  }
  return nullptr;
}

// AnchorElementUtils::ParseRelAttribute(): whether the rel of a link has
// `token`, in any case, or that of a form, whose HTMLFormElement asks its
// relList, in exactly that case.
bool HasRel(const Element& element, std::u16string_view token) {
  const std::u16string* const rel = element.FindAttribute(u"rel");
  const bool exact = element.IsHTMLElement() && element.LocalName() == u"form";
  return rel &&
         std::ranges::any_of(
             base::SplitStringPiece(*rel, u" \t\n\f\r", base::KEEP_WHITESPACE,
                                    base::SPLIT_WANT_NONEMPTY),
             [&](std::u16string_view relation) {
               return exact ? relation == token
                            : base::EqualsCaseInsensitiveASCII(relation, token);
             });
}

// Whether `a` and `b` are of one site, as BlinkSchemefulSite compares them.
bool IsSameSite(const url::Origin& a, const url::Origin& b) {
  return a.IsSameOriginWith(b) ||
         (!a.opaque() && !b.opaque() && a.scheme() == b.scheme() &&
          net::registry_controlled_domains::SameDomainOrHost(
              a, b,
              net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES));
}

// EnforceBlobUrlNoopenerIfNeeded(): whether a link of `window`, in `frame`,
// to `url` takes no opener: one to a blob: URL of another site than the
// top-level site of the document's storage key, which is the top-level
// frame's, or, for a credentialless document's key, which has a nonce, the
// document's own, as Window::StorageKey() keys it.
bool BlobUrlTakesNoOpener(const GURL& url, const Window& window, Frame& frame) {
  if (!url.SchemeIsBlob()) {
    return false;
  }
  const Window* const top = frame.Top().DomWindow();
  const Window& keyed =
      !top || (top != &window &&
               window.GetDocument().InCredentiallessPartition())
          ? window
          : *top;
  return !IsSameSite(BlobUrlRegistry::Get().OriginOf(url),
                     keyed.GetSecurityOrigin());
}

// A ping's type, the line that says where the link goes, and its body.
constexpr char kPingContentType[] = "Content-Type: text/ping";
constexpr char kPingToHeader[] = "Ping-To";
constexpr char kPingBody[] = "PING";

// What a ping hears of its response: nothing, as PingLoader fetches it with
// no client, but for taking its body, which the Session sends only as far as
// the Page has taken it.
class PingClient final : public FetchClient {
 public:
  void OnStarted(FetchController& controller) override {
    controller_ = &controller;
  }
  void OnResponseStarted(const FetchResponseHead& head) override {}
  void OnResponseBody(std::string bytes) override {
    controller_->TookBody(bytes.size());
  }
  void OnResponseEnded(int net_error) override {}

 private:
  raw_ptr<FetchController> controller_ = nullptr;
};

// PingLoader::SendLinkAuditPing(): to an HTTP or HTTPS URL, a keepalive POST
// of "PING" as text/ping, with Cache-Control: max-age=0 and Ping-To, the URL
// that the link goes to, of request context PING and initiator type "ping",
// with credentials, in mode no-cors and with no referrer, through the window's
// ResourceFetcher. Blink also sends Ping-From, the document's URL, from an
// http: document or to a URL of an origin that the window's can access, which
// the Page decides of the URL before any upgrade, and the Session writes, as
// it knows the URL of the window's document.
// Upstream: third_party/blink/renderer/core/loader/ping_loader.cc
void SendLinkAuditPing(Window& window,
                       const GURL& ping_url,
                       const std::string& destination) {
  if (!ping_url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  // A detached window sends none.
  Fetcher* const fetcher = window.GetFetcher();
  if (!fetcher) {
    return;
  }
  // A line that it cannot send fails in the network service, and never goes.
  if (!IsValidHeaderValue(destination)) {
    return;
  }
  // ResourceFetcher::PrepareRequest() holds it to the window's report-only
  // policies, upgrades it under upgrade-insecure-requests, and asks
  // FrameFetchContext::CanRequest(), which blocks one that the enforced ones
  // refuse, then a URL with a user or a password, mixed content, and last a
  // URL that may be dangling markup, each with an entry of its own.
  window.CheckCSPForRequest(ContentSecurityPolicy::RequestContext::kPing,
                            ping_url);
  GURL url = ping_url;
  const bool upgrade_if_insecure = MixedContentChecker::UpgradeInsecureRequest(
      window, ContentSecurityPolicy::RequestContext::kPing, url);
  if (!window.AllowedByEnforcedCSP(ContentSecurityPolicy::RequestContext::kPing,
                                   url) ||
      window.BlocksCredentialedSubresource(url) ||
      MixedContentChecker::ShouldBlockFetch(
          window, ContentSecurityPolicy::RequestContext::kPing, url, url,
          ContentSecurityPolicy::ReportingDisposition::kReport) ||
      ExecutionContext::BlocksDanglingMarkup(url)) {
    window.AddBlockedResourceTiming(url, u"ping", /*render_blocking=*/false);
    return;
  }
  // It goes from the link's window, whose frame's ResourceFetcher Blink
  // fetches it through, whichever window's script clicked the link.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  std::optional<v8::Context::Scope> context_scope;
  if (window.HasContext() &&
      window.ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context)) {
    context_scope.emplace(context);
  }
  FetchRequestData request;
  request.method = "POST";
  request.url = url.spec();
  request.upgrade_if_insecure = upgrade_if_insecure;
  // SecurityOrigin::CanAccess() of a fresh origin of the ping's own URL: the
  // same origin, which an opaque one never is, and no domain that
  // document.domain set, which the fresh one has none of.
  request.ping_from = GURL(window.Url()).SchemeIs(url::kHttpScheme) ||
                      window.CanAccessOriginOf(ping_url);
  request.headers = base::StrCat(
      {kPingContentType, "\n", kPingToHeader, ": ", destination, "\n"});
  request.body = kPingBody;
  request.referrer = kNoReferrer;
  request.referrer_policy = FetchReferrerPolicy::kNoReferrer;
  request.keepalive = true;
  request.is_ping = true;
  request.initiator_type = u"ping";
  fetcher->Fetch(std::move(request), std::make_unique<PingClient>());
}

}  // namespace

WindowFeatures RelWindowFeatures(const Element& element,
                                 std::u16string_view target) {
  WindowFeatures features;
  features.noreferrer = HasRel(element, u"noreferrer");
  features.noopener = features.noreferrer || HasRel(element, u"noopener") ||
                      (base::EqualsCaseInsensitiveASCII(target, u"_blank") &&
                       !HasRel(element, u"opener"));
  return features;
}

void SendLinkPings(const Element& link,
                   Window& window,
                   const std::string& destination) {
  // AnchorElementUtils::SendPings(): with hyperlink auditing on, as Chrome
  // has it by default, the URLs of the ping attribute, split at HTML spaces,
  // each resolved as the document resolves a URL, unless the value holds a
  // line break or a tab and a "<", which may be dangling markup.
  const std::u16string* const ping = link.FindAttribute(u"ping");
  if (!ping) {
    return;
  }
  if (ping->find_first_of(u"\n\r\t") != std::u16string::npos &&
      ping->find(u'<') != std::u16string::npos) {
    return;
  }
  Document& document = link.GetDocument();
  // SpaceSplitString keeps each token once, in the order they first come.
  std::vector<std::u16string_view> tokens;
  std::set<std::u16string_view> seen;
  std::u16string_view rest = *ping;
  while (!rest.empty()) {
    const auto start = std::ranges::find_if_not(rest, IsHTMLSpace);
    rest.remove_prefix(start - rest.begin());
    const auto end = std::ranges::find_if(rest, IsHTMLSpace);
    const std::u16string_view token = rest.substr(0, end - rest.begin());
    rest.remove_prefix(token.size());
    if (!token.empty() && seen.insert(token).second) {
      tokens.push_back(token);
    }
  }
  for (const std::u16string_view token : tokens) {
    SendLinkAuditPing(window, document.CompleteUrl(token), destination);
  }
}

bool LinkDownloads(const Element& link, const Window& window, const GURL& url) {
  // AnchorElementUtils::HandleDownloadAttribute(), for a URL whose content
  // the window's origin can read, as SecurityOrigin::CanReadContent() has
  // it: an opaque origin reads data: URLs and the blob: URLs that it made
  // alone. A frame whose sandbox withholds downloads drops it, as
  // ShouldInterveneDownloadByFramePolicy() has it; else Chrome hands it to
  // its download manager, with no navigation, a Known Gap, which starts no
  // request.
  const url::Origin origin = window.GetSecurityOrigin();
  return link.FindAttribute(u"download") &&
         (url.SchemeIs("data") ||
          (url.SchemeIsBlob()
               ? BlobUrlRegistry::Get().OriginOf(url).IsSameOriginWith(origin)
               : origin.IsSameOriginWith(url)));
}

void FollowLink(Element& link,
                const GURL& url,
                std::u16string target,
                const Event& event) {
  Window* const window = link.GetDocument().DefaultView();
  if (!window) {
    return;
  }
  FrameLoadRequest request;
  request.url = url;
  request.reason = ClientNavigationReason::kAnchorClick;
  request.source_element = &link;
  request.origin_window = window;
  request.user_gesture = HasUserGesture(*window);
  request.from_trusted_event = event.IsTrusted();
  request.navigation_policy = NavigationPolicyForFrame(
      NavigationPolicyFromEvent(&event, *window), !event.IsTrusted(), *window);
  // FrameLoadRequest::CleanNavigationTarget(): a target that may hold markup
  // left open is a new window's. FindOrCreateFrameForNavigation() looks for
  // it, and any name of no frame, _blank among them, opens a new window, as
  // the link's rel asks, which Chrome's pop-up blocker refuses without the
  // user's activation, unless the Session allows pop-ups, and then nothing
  // navigates. The Page program's own window has no frame, and names itself
  // alone.
  if (target.find_first_of(u"\n\r\t") != std::u16string::npos &&
      target.find(u'<') != std::u16string::npos) {
    target = u"_blank";
  }
  WindowFeatures features = RelWindowFeatures(link, target);
  // AnchorElementUtils::HandleRelAttribute(): noreferrer sends no referrer to
  // whichever frame the link navigates.
  if (features.noreferrer) {
    request.referrer_policy = FetchReferrerPolicy::kNoReferrer;
  }
  // A GetNavigationPolicy() value other than kNavigationPolicyCurrentTab
  // indicates that a user event modified the navigation policy (e.g., a
  // ctrl-click). Let the user's action override any target attribute: the
  // link's own frame asks the browser for a new tab or window.
  if (request.navigation_policy != NavigationPolicy::kCurrentTab) {
    Navigate(*window, request, FrameLoadType::kStandard);
    return;
  }
  Window* navigated = window;
  bool without_opener = false;
  if (Frame* const frame = window->GetFrame()) {
    if (BlobUrlTakesNoOpener(url, *window, *frame)) {
      features.noopener = true;
    }
    const FrameForNavigation found = FindOrCreateFrameForNavigation(
        *frame, target, url, features, WindowContainerType::kNormal);
    navigated = found.frame ? found.frame->DomWindow() : nullptr;
    without_opener = found.new_window && !found.frame->Opener();
  } else if (!target.empty() &&
             !base::EqualsCaseInsensitiveASCII(target, u"_self") &&
             !base::EqualsCaseInsensitiveASCII(target, u"_top") &&
             !base::EqualsCaseInsensitiveASCII(target, u"_parent")) {
    navigated = nullptr;
  }
  if (!navigated) {
    return;
  }
  if (without_opener) {
    LoadWindowWithNoOpener(*navigated, request);
    return;
  }
  Navigate(*navigated, request, FrameLoadType::kStandard);
}

void HTMLAnchorElementBase::HandleClick(Event& event) {
  event.SetDefaultHandled();
  Document& document = GetDocument();
  Window* const window = document.DefaultView();
  if (!window) {
    return;
  }
  // An area element that is not connected follows nothing; an a element does.
  if (!IsConnected() && HasHTMLTagName(u"area")) {
    return;
  }
  const std::u16string* const href = FindAttribute(u"href");
  if (!href) {
    return;
  }
  const GURL url = document.CompleteUrl(StripHTMLSpaces(*href));
  // The pings go before the download and the navigation, as Chrome schedules
  // them before the frame loads.
  // Blink's KURL::GetString(), which gives what a URL that does not resolve
  // keeps of its text.
  SendLinkPings(*this, *window,
                url.is_valid()
                    ? url.spec()
                    : document.UnresolvedUrlSpec(StripHTMLSpaces(*href)));
  // referrerpolicy changes no Referer: a Known Gap.
  if (LinkDownloads(*this, *window, url)) {
    return;
  }
  // GetEffectiveTarget(): the target attribute, else, or for an empty one,
  // the document's base target.
  const std::u16string* const attribute = FindAttribute(u"target");
  const bool named = attribute && !attribute->empty();
  const std::u16string* const base = named ? nullptr : BaseTarget(document);
  std::u16string target;
  if (named) {
    target = *attribute;
  } else if (base) {
    target = *base;
  }
  FollowLink(*this, url, std::move(target), event);
}

// static
HTMLAnchorElement* HTMLAnchorElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLAnchorElement>(document);
}

HTMLAnchorElement::HTMLAnchorElement(Document& document)
    : HTMLAnchorElementBase(document, u"a") {}

const bindings::WrapperTypeInfo* HTMLAnchorElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLAnchorElement::kWrapperTypeInfo;
}

Element::FocusableState HTMLAnchorElementBase::SupportsFocus() const {
  if (IsLiveLink()) {
    return FocusableState::kFocusable;
  }
  return HTMLElement::SupportsFocus();
}

Element::FocusableState HTMLAnchorElementBase::IsFocusableState() const {
  if (!IsFocusableStyle()) {
    return FocusableState::kNotFocusable;
  }
  if (FindAttribute(u"href")) {
    return SupportsFocus();
  }
  return HTMLElement::IsFocusableState();
}

bool HTMLAnchorElementBase::IsKeyboardFocusable() const {
  if (!IsFocusableStyle()) {
    return false;
  }
  // ChromeClient::TabsToLinks() holds in Chrome, so a link is reached as any
  // other element.
  return HTMLElement::IsKeyboardFocusable();
}

}  // namespace mitto
