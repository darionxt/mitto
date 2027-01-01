// Copyright 2012 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) Research In Motion Limited 2009. All rights reserved.
// Copyright (C) 2011 Kris Jordan <krisjordan@gmail.com>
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

#include "mitto/dom/frame_loader.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/create_window.h"
#include "mitto/dom/document.h"
#include "mitto/dom/error_reporting.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/fetch_later.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/hash_change_event.h"
#include "mitto/dom/history.h"
#include "mitto/dom/history_item.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/navigate_event.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/dom/navigation_rate_limiter.h"
#include "mitto/dom/navigation_scroll.h"
#include "mitto/dom/pop_state_event.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/mime_types.h"
#include "mitto/navigation_csp.h"
#include "mitto/url_user_info.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace mitto {
namespace {

// content::kBlockedURL, which Chrome's browser navigates to in place of a URL
// that it refuses.
// Upstream: content/public/common/url_constants.h
constexpr char kBlockedUrl[] = "about:blank#blocked";

// The rate limiter of `window`'s frame, or of the Page program's own window,
// which has no frame.
NavigationRateLimiter& RateLimiterOf(Window& window) {
  if (Frame* const frame = window.GetFrame()) {
    return frame->GetNavigationRateLimiter();
  }
  static base::NoDestructor<NavigationRateLimiter> frameless;
  return *frameless;
}

// Whether `a` and `b` are the same but for their fragments.
bool EqualIgnoringFragment(const GURL& a, const GURL& b) {
  return a.GetWithoutRef() == b.GetWithoutRef();
}

// The frame of the window, which a navigation takes, stops waiting with the
// navigation that loading=lazy deferred, as Blink's LocalFrame::Navigate() and
// FrameLoader::StartNavigation() cancel it.
void CancelPendingLazyLoad(const Window& window) {
  const Frame* const frame = window.GetFrame();
  if (HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr) {
    owner->CancelPendingLazyLoad();
  }
}

// KURL::ElidedString(): a URL longer than 1024 characters keeps its first
// 511 and its last 510, with "..." between them.
std::string Elided(std::string_view spec) {
  if (spec.size() <= 1024) {
    return std::string(spec);
  }
  return base::StrCat(
      {spec.substr(0, 511), "...", spec.substr(spec.size() - 510)});
}

std::string Elided(const GURL& url) {
  return Elided(url.possibly_invalid_spec());
}

// network_utils::IsDataURLMimeTypeSupported(): whether Chrome would show what
// a data: URL holds, by the MIME type before its first comma, text/plain for
// none, as net::DataURL::Parse() reads it. One without a comma is no data:
// URL at all.
bool IsDataUrlMimeTypeSupported(const GURL& url) {
  const std::string_view content = url.GetContentPiece();
  const size_t comma = content.find(',');
  if (comma == std::string_view::npos) {
    return false;
  }
  std::string_view mime_type = content.substr(0, comma);
  mime_type = mime_type.substr(0, mime_type.find(';'));
  mime_type = base::TrimWhitespaceASCII(mime_type, base::TRIM_ALL);
  return IsSupportedMimeType(mime_type.empty() ? "text/plain" : mime_type);
}

// Whether a document whose origin may not access `window`'s starts a
// navigation, as Blink asks SecurityOrigin::CanAccess(), which document.domain
// changes.
bool IsOfAnotherOrigin(const Window* origin_window, const Window& window) {
  return origin_window && !Window::CanAccessFrame(*origin_window, window);
}

// Whether that document is in another process, where `window`'s frame is a
// remote one.
bool IsOfAnotherProcess(const Window* origin_window, const Window& window) {
  return origin_window &&
         !IsInSameProcess(origin_window->Process(), window.Process());
}

// FrameLoadRequest::Form(): the form that `element` is, or the form owner of
// the form control that it is, or null.
const HTMLFormElement* FormOf(const Element* element) {
  if (!element || !element->IsHTMLElement()) {
    return nullptr;
  }
  if (element->HasHTMLTagName(u"form")) {
    return static_cast<const HTMLFormElement*>(element);
  }
  const auto* const html = static_cast<const HTMLElement*>(element);
  return html->IsFormControlElement()
             ? static_cast<const HTMLFormControlElement*>(html)->Form()
             : nullptr;
}

// LocalFrame::NavigationShouldReplaceCurrentHistoryEntry(): a navigation to
// the document's own URL, and one that a script starts while the document
// loads without the user's activation, but for a link and window.open(),
// replace the current entry.
bool ShouldReplaceCurrentEntry(Window& window,
                               const FrameLoadRequest& request) {
  Document& document = window.GetDocument();
  // RemoteFrame::Navigate(): a document of another process knows neither this
  // one's URL nor whether it loads.
  if (IsOfAnotherProcess(request.origin_window, window)) {
    return false;
  }
  // ShouldReplaceForSameUrlNavigation(): forms push even to the same URL,
  // and a document of another origin would tell the URL by it.
  if (request.url == GURL(document.UrlForBinding()) &&
      !FormOf(request.source_element) &&
      !IsOfAnotherOrigin(request.origin_window, window)) {
    return true;
  }
  // Form submissions targeting another window should not replace.
  if (FormOf(request.source_element) && request.origin_window &&
      request.origin_window != &window) {
    return false;
  }
  // If the load event has finished or the user initiated the navigation,
  // don't replace.
  const Frame* const frame = window.GetFrame();
  return !document.LoadEventFinished() &&
         !(frame && frame->HasTransientUserActivation()) &&
         request.reason != ClientNavigationReason::kNone &&
         request.reason != ClientNavigationReason::kAnchorClick;
}

// CalculateClientRedirectPolicy(): a navigation away from a document other
// than the initial about:blank, or the synchronous one, until document.open()
// (FrameLoader::IsOnInitialEmptyDocument()), is a client redirect, but for a
// link's, a form's, one of window.open() and a script's that does not replace
// the current entry. A document of another process asks Chrome's browser,
// which starts the navigation with no client_side_redirect_url
// (RemoteFrame::Navigate(), NavigationRequest::Create()).
// Upstream: third_party/blink/renderer/core/loader/frame_loader.cc
// Upstream: content/browser/renderer_host/navigation_request.cc
bool IsClientRedirect(const Window& window,
                      const FrameLoadRequest& request,
                      FrameLoadType type) {
  const Document& document = window.GetDocument();
  if ((document.IsInitialOrSynchronousAboutBlank() && !document.WasOpened()) ||
      IsOfAnotherProcess(request.origin_window, window)) {
    return false;
  }
  switch (request.reason) {
    case ClientNavigationReason::kNone:
    case ClientNavigationReason::kAnchorClick:
    case ClientNavigationReason::kFormSubmissionGet:
    case ClientNavigationReason::kFormSubmissionPost:
      return false;
    case ClientNavigationReason::kFrameNavigation:
      return type == FrameLoadType::kReplaceCurrentItem;
    case ClientNavigationReason::kReload:
    case ClientNavigationReason::kMetaTagRefresh:
    case ClientNavigationReason::kHttpHeaderRefresh:
      return true;
  }
  NOTREACHED();
}

// Fires hashchange at the current window, from its task.
void FireHashChange(std::u16string old_url, std::u16string new_url) {
  Window::Current().DispatchEvent(
      HashChangeEvent::CreateTrusted(old_url, new_url));
}

// Queues hashchange at the window, from a task of the DOM manipulation task
// source, if `url` differs from `old_url` only in its fragment, as Blink's
// CommitSameDocumentNavigationInternal() enqueues it before the commit.
void MaybeEnqueueHashChange(Window& window,
                            const GURL& url,
                            const GURL& old_url) {
  const bool hash_change =
      EqualIgnoringFragment(url, old_url) &&
      (url.has_ref() != old_url.has_ref() || url.ref() != old_url.ref());
  if (hash_change && window.GetTasks()) {
    window.GetTasks()->PostTask(
        TaskType::kDOMManipulation,
        base::BindOnce(&FireHashChange, base::UTF8ToUTF16(old_url.spec()),
                       base::UTF8ToUTF16(url.spec())));
  }
}

// FrameLoader::ShouldPerformFragmentNavigation(): a GET, not a form's POST,
// and not of a frameset, which a link in a frame of it loads again.
bool ShouldPerformFragmentNavigation(const Document& document,
                                     const FrameLoadRequest& request,
                                     const GURL& url,
                                     FrameLoadType type) {
  return !request.post_body && type != FrameLoadType::kReload &&
         url.has_ref() &&
         EqualIgnoringFragment(url, GURL(document.UrlForBinding())) &&
         !document.IsFrameSet();
}

// Fires load at the element of the current window's frame, unless another has
// taken the place of the document's load number `load`, or another document
// the document's, as its DocumentLoader's task goes with it in Blink.
void DispatchOwnerLoad(cppgc::WeakPersistent<Document> document,
                       uint64_t load) {
  Window& window = Window::Current();
  Frame* const frame = window.GetFrame();
  if (document && window.HasDocument() &&
      &window.GetDocument() == document.Get() &&
      document->OwnerLoad() == load && frame && frame->Owner()) {
    frame->Owner()->DispatchLoad();
  }
}

// DocumentLoader::CommitSameDocumentNavigationInternal() for a navigation of
// the window's document to `url`, its own but for the fragment, which the
// document of `origin_window` started, if any.
void CommitFragment(Window& window,
                    const GURL& url,
                    FrameLoadType type,
                    const Window* origin_window) {
  Document& document = window.GetDocument();
  document.EnsureNavigationScroll().SaveScrollState();
  MaybeEnqueueHashChange(window, url, GURL(document.UrlForBinding()));
  UpdateForSameDocumentNavigation(window, url, /*history_item=*/nullptr,
                                  SameDocumentNavigationType::kFragment,
                                  /*state=*/nullptr, type,
                                  /*fire_popstate=*/true);
  if (!window.HasContext()) {
    return;
  }
  // The frame's element hears load of it, as of a document that it would have
  // loaded, so the initiator cannot tell the URL by it: once for what comes
  // within the delay. Blink asks whether the initiator may access the frame's
  // origin again after the events, where document.domain may have changed it,
  // as the frame's process has the initiator's origin: without its domain
  // where the browser brought the navigation from another process.
  if (origin_window &&
      !Window::CanAccessFrame(*origin_window, window, /*viewer=*/window) &&
      !document.LoadEventStillNeeded() && window.GetFrame() &&
      window.GetFrame()->Owner() && window.GetTasks()) {
    window.GetTasks()->PostDelayedTask(
        TaskType::kInternalLoading,
        base::BindOnce(&DispatchOwnerLoad,
                       cppgc::WeakPersistent<Document>(&document),
                       document.TakeOwnerLoad()),
        base::Milliseconds(100));
  }
  // After the events of the commit: this navigation's fragment indicates the
  // document's target, also when a listener has navigated on meanwhile, as
  // Blink takes the URL that it commits.
  document.EnsureNavigationScroll().ProcessScrollForSameDocumentNavigation(
      url, type, /*offset=*/std::nullopt, ScrollRestorationType::kAuto);
}

// DocumentLoader::CommitSameDocumentNavigation() for a navigation to a
// fragment: the document takes `url` at once, a new entry or the current one
// replaced, the Session hears of it, popstate fires at the window with a null
// state, and hashchange from a task of the DOM manipulation task source if the
// fragment changed. `from_browser` says that another process's document
// started it, so it has come in a task of its own.
void CommitSameDocumentNavigation(Window& window,
                                  const FrameLoadRequest& request,
                                  FrameLoadType type,
                                  bool from_browser) {
  const GURL& url = request.url;
  // The navigate event first, which may cancel it, or intercept it, which
  // commits it already.
  Navigation::NavigateParams params;
  params.url = url;
  params.fragment = true;
  params.load_type = type;
  params.source_element = request.source_element;
  params.user_initiated = request.from_trusted_event;
  if (window.Navigation()->DispatchNavigateEvent(params) !=
      Navigation::DispatchResult::kContinue) {
    return;
  }
  if (!IsOfAnotherOrigin(request.origin_window, window) || from_browser) {
    CommitFragment(window, url, type, request.origin_window);
    return;
  }
  // From a task of its own for a document of another origin, which would time
  // the commit.
  if (window.GetTasks()) {
    window.GetTasks()->PostTask(
        TaskType::kInternalLoading,
        base::BindOnce(
            [](cppgc::WeakPersistent<Document> document,
               cppgc::Persistent<Window> origin_window, const GURL& url,
               FrameLoadType type) {
              Window& window = Window::Current();
              if (document && window.HasDocument() &&
                  &window.GetDocument() == document.Get()) {
                CommitFragment(window, url, type, origin_window.Get());
              }
            },
            cppgc::WeakPersistent<Document>(&window.GetDocument()),
            cppgc::Persistent<Window>(request.origin_window), url, type));
  }
}

// RenderFrameImpl::CommitSameDocumentNavigation() of a navigation that a
// document of another process, `origin_window`'s, started: `document` goes
// there, if it is still the current window's. One whose URL has changed
// meanwhile, so it is no fragment's any more, starts again, as the browser has
// it, unless the frame that started it has gone.
void CommitFragmentFromBrowser(cppgc::WeakPersistent<Document> document,
                               cppgc::Persistent<Window> origin_window,
                               FrameLoadRequest request,
                               FrameLoadType type) {
  Window& window = Window::Current();
  if (!document || !window.HasDocument() ||
      &window.GetDocument() != document.Get()) {
    return;
  }
  request.origin_window = origin_window.Get();
  if (ShouldPerformFragmentNavigation(*document, request, request.url, type)) {
    CommitSameDocumentNavigation(window, request, type, /*from_browser=*/true);
  } else if (origin_window && origin_window->HasContext()) {
    StartNavigation(window, request, type);
  }
}

// Runs the script of a javascript: URL of `document` in the current window,
// from its task, as Blink's ScriptController::ExecuteJavaScriptURL() does: the
// URL's text after the scheme, its escapes decoded as UTF-8, run as a classic
// script. A string that it gives takes the document's place, unless the script
// took the frame or its document away, or started a navigation of the frame.
void ExecuteJavaScriptUrl(Document& document, std::u16string source) {
  Window& window = Window::Current();
  if (!window.GetFrame()) {
    return;
  }
  const NavigationClient* const navigation = window.GetNavigationClient();
  const bool had_navigation =
      navigation && navigation->HasProvisionalNavigation();
  // LocalDOMWindow::CheckAndGetJavascriptUrl(): the window's own policies,
  // then the require-trusted-types-for pre-navigation check, which leave an
  // empty script to run once they refuse the source.
  std::optional<std::u16string> checked;
  if (AllowInlineJavascriptUrl(window, source, /*element=*/nullptr)) {
    checked = TrustedTypesCheckForJavascriptURLinNavigation(source, &window);
  }
  // The default policy may have taken the frame or its document away, which
  // leaves the script nowhere to run, as
  // ClassicScript::RunScriptAndReturnValue() finds no script state of a window
  // without a frame, and a sandbox keeps any script from running, an empty
  // one too, as it does there.
  if (!window.GetFrame() || !window.HasDocument() ||
      &window.GetDocument() != &document ||
      !window.CanExecuteScripts(/*about_to_execute=*/true) || !checked) {
    return;
  }
  source = *std::move(checked);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  std::optional<std::u16string> value;
  {
    // RunScriptAndReturnValue(): the script's microtasks run as it ends,
    // before anything looks at what it did.
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kRunMicrotasks);
    const v8::TryCatch try_catch(isolate);
    v8::Local<v8::String> code;
    v8::Local<v8::Script> script;
    // ClassicScript::CreateUnspecifiedScript(): no URL of its own, and its
    // errors, a SyntaxError among them, go to the window as they are.
    v8::ScriptOrigin origin = ClassicScriptOrigin(v8::String::Empty(isolate),
                                                  /*muted_errors=*/false, 0, 0);
    v8::Local<v8::Value> result;
    if (source.size() <= static_cast<size_t>(v8::String::kMaxLength) &&
        v8::String::NewFromTwoByte(
            isolate, reinterpret_cast<const uint16_t*>(source.data()),
            v8::NewStringType::kNormal, base::checked_cast<int>(source.size()))
            .ToLocal(&code) &&
        v8::Script::Compile(context, code, &origin).ToLocal(&script) &&
        script->Run(context).ToLocal(&result) && result->IsString()) {
      const v8::Local<v8::String> text = result.As<v8::String>();
      std::u16string string(text->Length(), u'\0');
      text->WriteV2(isolate, 0, text->Length(),
                    reinterpret_cast<uint16_t*>(string.data()));
      // FillStaticResponse() takes the string as UTF-8, a lone surrogate
      // replaced, as kStrictReplacingErrors has it.
      value = base::UTF8ToUTF16(base::UTF16ToUTF8(string));
    }
    ReportScriptException(isolate, try_catch);
  }
  if (!value) {
    return;
  }
  // If a navigation begins during the javascript: url's execution, ignore
  // the return value of the script. Otherwise, replacing the document with a
  // string result would cancel the navigation. A form submission that the
  // script planned counts, as Blink's IsFormSubmissionPending() does.
  Frame* const frame = window.GetFrame();
  if (frame && window.HasDocument() && &window.GetDocument() == &document &&
      !(!had_navigation &&
        ((navigation && navigation->HasProvisionalNavigation()) ||
         window.IsFormSubmissionPending()))) {
    frame->CommitJavaScriptUrlResult(*std::move(value));
  }
}

// Document::ExecuteJavaScriptUrls(): the javascript: URLs that wait run in
// turn, until one takes the frame or its document away, and the document then
// checks whether it has loaded.
void ExecuteJavaScriptUrls(const cppgc::WeakPersistent<Document>& document,
                           uint64_t task) {
  if (!document) {
    return;
  }
  // A task that a cancel left behind does nothing, as Blink cancels it, not
  // even the document's check of whether it has loaded, and none runs once
  // the document is no longer its frame's, as Blink's loop stops once the
  // document has lost its frame.
  std::optional<std::vector<std::u16string>> sources =
      document->TakePendingJavaScriptUrls(task);
  if (!sources) {
    return;
  }
  const auto current = [&document] {
    Window* const window = document->DefaultView();
    return window && window->GetFrame() && window->HasDocument() &&
           &window->GetDocument() == document.Get();
  };
  for (std::u16string& source : *sources) {
    if (!current()) {
      return;
    }
    ExecuteJavaScriptUrl(*document, std::move(source));
  }
  if (current()) {
    document->CheckCompleted();
  }
}

// Document::ProcessJavaScriptUrl(): the script of `url` runs from a task of
// the networking task source, with any other that waits. The initial
// about:blank's load event waits for it, and its frame loads meanwhile.
void ProcessJavaScriptUrl(Window& window, const GURL& url) {
  if (!window.GetTasks()) {
    return;
  }
  Document& document = window.GetDocument();
  if (document.IsInitialEmptyDocument()) {
    document.SetLoadEventProgress(
        Document::LoadEventProgress::kLoadEventNotRun);
  }
  if (const std::optional<uint64_t> task =
          document.AddPendingJavaScriptUrl(JavascriptUrlSource(url))) {
    window.GetTasks()->PostTask(
        TaskType::kNetworking,
        base::BindOnce(&ExecuteJavaScriptUrls,
                       cppgc::WeakPersistent<Document>(&document), *task));
  }
}

// Who hears of a violation that a navigation's check finds.
constexpr uint64_t kInitiator = 1;
constexpr uint64_t kParent = 2;

// The window of the parent of `window`'s frame, if it has one with a
// document.
const Window* ParentWindowOf(const Window& window) {
  const Frame* const frame = window.GetFrame();
  if (!frame || !frame->Parent()) {
    return nullptr;
  }
  const Window* const parent = frame->Parent()->DomWindow();
  return parent && parent->HasDocument() ? parent : nullptr;
}

NavigationCspDocument NavigationCspDocumentOf(
    const Window& window,
    uint64_t id,
    std::vector<network::ContentSecurityPolicy> policies) {
  NavigationCspDocument document;
  document.document = id;
  document.origin = window.GetSecurityOrigin();
  document.policies = std::move(policies);
  return document;
}

// LocalFrameMojoHandler::ReportContentSecurityPolicyViolation(): the
// initiator and the parent hear of the browser's violations, each while it
// has its context.
void ReportBrowserViolations(
    const std::vector<NavigationCspViolation>& violations,
    const Window* initiator,
    const Window* parent) {
  for (const NavigationCspViolation& found : violations) {
    const Window* const hears =
        found.document == kInitiator ? initiator : parent;
    if (hears && hears->HasContext()) {
      hears->GetDocument().GetContentSecurityPolicy()->ReportBrowserViolation(
          found.violation);
    }
  }
}

// What the start of a navigation of `window`, which `origin_window` starts, is
// held to: a form's submission to the initiator's form-action, and a frame's
// navigation to `parent_policies`, its parent's.
NavigationCsp NavigationCspOf(
    const Window& window,
    const Window& origin_window,
    bool is_form_submission,
    const std::vector<network::ContentSecurityPolicy>& parent_policies) {
  NavigationCsp csp;
  if (is_form_submission) {
    csp.initiator = NavigationCspDocumentOf(origin_window, kInitiator,
                                            origin_window.GetDocument()
                                                .GetContentSecurityPolicy()
                                                ->GetParsedPolicies());
  }
  if (const Window* const parent = ParentWindowOf(window)) {
    csp.parent = NavigationCspDocumentOf(*parent, kParent, parent_policies);
  }
  return csp;
}

// NavigationRequest::CheckContentSecurityPolicy() as the navigation of
// `window` to `url` starts, which `origin_window` starts, for a URL that is
// neither HTTP nor HTTPS nor about:, as Chrome's browser checks it with the
// policies that each document has then: a form's submission against the
// initiator's form-action, and a frame's against `parent_policies`, its
// parent's, whose frame-src checks the response of a data: or blob: URL once
// the Page has one (CheckLocalNavigationResponseCsp()).
NavigationCspResult CheckLocalNavigationCsp(
    const Window& window,
    const Window& origin_window,
    const GURL& url,
    bool is_form_submission,
    const network::SourceLocation& source_location,
    const std::vector<network::ContentSecurityPolicy>& parent_policies) {
  NavigationCsp csp = NavigationCspOf(window, origin_window, is_form_submission,
                                      parent_policies);
  csp.source_location = source_location;
  if (!csp.initiator && !csp.parent) {
    return NavigationCspResult::kAllowed;
  }
  NavigationCspCheck check =
      CheckNavigationCsp(csp, url, url, /*has_followed_redirect=*/false,
                         /*url_upgraded_after_redirect=*/false,
                         /*is_response_check=*/false);
  ReportBrowserViolations(check.violations, &origin_window,
                          ParentWindowOf(window));
  return check.result;
}

}  // namespace

// Document::OutgoingReferrer(): none for a document of an opaque origin, and
// otherwise the URL of the window's document, or for a srcdoc document of its
// parent's, up to one that is none, stripped for use as a referrer.
GURL OutgoingReferrer(const Window& window) {
  if (window.GetSecurityOrigin().opaque()) {
    return GURL();
  }
  const Window* source = &window;
  while (GURL(source->GetDocument().UrlForBinding()).IsAboutSrcdoc()) {
    const Frame* const frame = source->GetFrame();
    const Frame* const parent = frame ? frame->Parent() : nullptr;
    if (!parent || !parent->DomWindow() ||
        !parent->DomWindow()->HasDocument()) {
      break;
    }
    source = parent->DomWindow();
  }
  return GURL(source->GetDocument().UrlForBinding()).GetAsReferrer();
}

// FrameLoader::ShouldClose(): beforeunload at the window's document, then at
// each document of its frames, the frames under them among them, in tree
// order, as they were when it started, while no navigation of the window's
// frame starts. A frame that a listener took away gets none. Whether the
// navigation may go on.
bool DispatchBeforeUnloadEvents(Window& window) {
  Frame* const frame = window.GetFrame();
  std::vector<Frame*> descendants;
  std::optional<FrameNavigationDisabler> navigation_disabler;
  if (frame) {
    std::vector<Frame*> pending = {frame};
    while (!pending.empty()) {
      Frame* const parent = pending.back();
      pending.pop_back();
      if (parent != frame) {
        descendants.push_back(parent);
      }
      for (size_t index = parent->ChildCount(); index > 0; --index) {
        pending.push_back(parent->ChildAt(index - 1));
      }
    }
    navigation_disabler.emplace(*frame);
  }
  // The window's document opens nothing while any of them runs its
  // listeners, a frame's that reaches it included.
  Document& document = window.GetDocument();
  const IgnoreOpensDuringUnloadCountIncrementer ignore_opens_during_unload(
      document);
  // A frame that went keeps its window for what still runs of it, which has
  // lost its frame.
  const auto remaining = [frame](Frame* descendant) -> Document* {
    Window* const descendant_window = descendant->DomWindow();
    if (!descendant_window || descendant_window->GetFrame() != descendant ||
        !descendant->IsDescendantOf(*frame) ||
        !descendant_window->HasDocument()) {
      return nullptr;
    }
    return &descendant_window->GetDocument();
  };
  bool did_allow_navigation = false;
  if (!document.DispatchBeforeUnloadEvent(did_allow_navigation)) {
    return false;
  }
  for (Frame* const descendant : descendants) {
    Document* const descendant_document = remaining(descendant);
    if (descendant_document &&
        !descendant_document->DispatchBeforeUnloadEvent(did_allow_navigation)) {
      return false;
    }
  }
  // Once none has kept the navigation from going on, each document that is
  // left will unload, whether or not it has a body yet, as
  // BeforeUnloadDoneWillUnload() has it.
  document.BeforeUnloadDoneWillUnload();
  for (Frame* const descendant : descendants) {
    if (Document* const descendant_document = remaining(descendant)) {
      descendant_document->BeforeUnloadDoneWillUnload();
    }
  }
  return true;
}

void Navigate(Window& window,
              const FrameLoadRequest& request,
              FrameLoadType type) {
  CancelPendingLazyLoad(window);
  if (!CanProceedWithNavigation(window)) {
    return;
  }
  if (type == FrameLoadType::kStandard &&
      NavigationShouldReplaceCurrentHistoryEntry(window, request)) {
    type = FrameLoadType::kReplaceCurrentItem;
  }
  StartNavigation(window, request, type);
}

bool NavigationShouldReplaceCurrentHistoryEntry(
    Window& window,
    const FrameLoadRequest& request) {
  return !request.force_history_push &&
         ShouldReplaceCurrentEntry(window, request);
}

bool HasUserGesture(const Window& window) {
  const Frame* const frame = window.GetFrame();
  return frame && frame->HasTransientUserActivation();
}

void StartNavigation(Window& window,
                     const FrameLoadRequest& request,
                     FrameLoadType type) {
  CancelPendingLazyLoad(window);
  Document& document = window.GetDocument();
  // One that does not parse goes on, as Blink's does, to the browser.
  GURL url = request.url;
  // FrameLoader::AllowRequestForThisFrame(): a javascript: URL first goes
  // through the policies of the window that starts the navigation, which
  // report at the frame's element.
  if (url.SchemeIs(url::kJavaScriptScheme) && request.origin_window &&
      !AllowInlineJavascriptUrl(
          *request.origin_window, JavascriptUrlSource(url),
          window.GetFrame() ? window.GetFrame()->Owner() : nullptr)) {
    return;
  }
  if (!CanDisplay(request.origin_window ? *request.origin_window : window,
                  url)) {
    return;
  }
  // A top-level frame shows no filesystem: URL and no data: URL that a page
  // navigates it to, but one that would be a download, as Chrome's browser
  // blocks it for the main frame only. A frame's goes on, and so does a
  // filesystem: URL that a document of another process starts, to the browser.
  const Frame* const frame = window.GetFrame();
  if ((!frame || !frame->Parent()) &&
      request.reason != ClientNavigationReason::kReload &&
      ((url.SchemeIsFileSystem() &&
        !IsOfAnotherProcess(request.origin_window, window)) ||
       (url.SchemeIs(url::kDataScheme) && IsDataUrlMimeTypeSupported(url)))) {
    window.AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Not allowed to navigate top frame to ", url.scheme(),
                      " URL: ", Elided(url)}));
    return;
  }
  // FrameLoadRequest's constructor: the referrer and the policy that the
  // initiator has now, whatever the events below change.
  const Window& origin_window =
      request.origin_window ? *request.origin_window : window;
  const GURL referrer =
      request.referrer ? *request.referrer : OutgoingReferrer(origin_window);
  const FetchReferrerPolicy referrer_policy =
      request.referrer ||
              request.referrer_policy != FetchReferrerPolicy::kDefault
          ? request.referrer_policy
          : origin_window.GetDocument().GetReferrerPolicy();
  // FrameLoadRequest's constructor asks the frame of the window that starts it.
  const bool user_gesture =
      request.user_gesture || HasUserGesture(origin_window);
  // A form's submission, whose initiator's form-action Chrome's browser
  // checks, and a reload that sends a form's POST again, which
  // DetermineNavigationType() makes kWebNavigationTypeFormResubmittedReload,
  // so RenderFrameImpl's BeginNavigation() says it is a form's submission
  // too, of the document that reloads, as LocalFrame::Reload() makes it the
  // initiator. And where the navigation started, which a violation that the
  // browser finds of it names: a submission's as it began.
  const bool is_submitted =
      request.reason == ClientNavigationReason::kFormSubmissionGet ||
      request.reason == ClientNavigationReason::kFormSubmissionPost;
  const bool is_form_submission =
      is_submitted || (request.reason == ClientNavigationReason::kReload &&
                       request.post_body.has_value());
  const network::SourceLocation source_location =
      is_submitted
          ? request.source_location
          : ContentSecurityPolicy::CaptureSourceLocation(origin_window);
  // FrameNavigationDisabler and the page dismissal events: a navigation that
  // beforeunload, pagehide or unload starts does not start, nor one of a
  // frame whose document commits.
  if (document.PageDismissalEventBeingDispatched() ||
      (frame && !frame->IsNavigationAllowed())) {
    return;
  }
  // A navigation of the initial about:blank, or of the one that the first
  // navigation committed at once, which document.open() has not opened,
  // replaces it (FrameLoader::IsOnInitialEmptyDocument()).
  if (type == FrameLoadType::kStandard && document.IsOnInitialEmptyDocument()) {
    type = FrameLoadType::kReplaceCurrentItem;
  }
  if (request.navigation_policy == NavigationPolicy::kCurrentTab &&
      ShouldPerformFragmentNavigation(document, request, url, type)) {
    if (!IsOfAnotherProcess(request.origin_window, window)) {
      CommitSameDocumentNavigation(window, request, type,
                                   /*from_browser=*/false);
    } else if (NavigationClient* const client = window.GetNavigationClient()) {
      // It comes from the browser, in a task of its own, with no element.
      FrameLoadRequest kept = request;
      kept.source_element = nullptr;
      kept.from_trusted_event = false;
      kept.origin_window = nullptr;
      kept.referrer = referrer;
      kept.referrer_policy = referrer_policy;
      client->TakeFragmentFromAnotherProcess(
          user_gesture,
          base::BindOnce(&CommitFragmentFromBrowser,
                         cppgc::WeakPersistent<Document>(&document),
                         cppgc::Persistent<Window>(request.origin_window),
                         std::move(kept), type));
    }
    return;
  }
  if (url.SchemeIs(url::kJavaScriptScheme)) {
    // Nor one that does not parse, or that is for another tab or window, in
    // whose opaque origin it would be another origin's.
    if (!url.is_valid() ||
        request.navigation_policy != NavigationPolicy::kCurrentTab) {
      return;
    }
    // Not one that a document of another origin or agent cluster starts, as a
    // parent's of a frame that has navigated elsewhere, as Blink's FrameLoader
    // checks the origin window can reach the frame's, nor one that a document
    // without scripts starts.
    if (request.origin_window &&
        !Window::CanAccess(*request.origin_window, window)) {
      return;
    }
    // FrameLoader::AllowRequestForThisFrame(): nor with an element that now
    // withholds the frame's origin, whatever its document has.
    if (frame && frame->Owner() &&
        (frame->Owner()->GetSandboxFlags() & SandboxFlags::kOrigin) !=
            SandboxFlags::kNone) {
      return;
    }
    if (request.origin_window &&
        !request.origin_window->CanExecuteScripts(/*about_to_execute=*/true)) {
      return;
    }
    ProcessJavaScriptUrl(window, url);
    return;
  }
  // Mojo carries no URL longer than url::kMaxURLChars, so Chrome's browser
  // gets none and navigates to about:blank#blocked, which a Page does not:
  // the navigation starts nothing, a Known Gap. So a navigation's request
  // always fits in a frame.
  if (url.possibly_invalid_spec().size() > url::kMaxURLChars) {
    return;
  }
  // RenderProcessHostImpl::FilterURL(): Chrome's browser makes one to a URL
  // that does not parse a navigation to about:blank#blocked, whichever element
  // or script starts it, which commits about:blank with a load event. The
  // navigate event names about:blank#blocked, where Blink's names what does
  // not parse. The top-level frame's starts nothing, as a navigation of it to
  // about:blank keeps the document, a Known Gap.
  if (!url.is_valid()) {
    if (!frame || !frame->Parent()) {
      return;
    }
    url = GURL(kBlockedUrl);
  }
  // FrameLoadRequest::SetFrameType(): a blob: URL names its Blob now, before
  // any listener can revoke it, as PublicURLManager::ResolveAsBlobURLToken()
  // asks the browser, which holds a frame's navigation, not the top-level
  // frame's, to the initiator's storage partition.
  std::optional<BlobUrlRegistry::Entry> blob_url_entry;
  if (url.SchemeIsBlob()) {
    blob_url_entry = frame && frame->Parent()
                         ? PublicUrlManager::Resolve(origin_window, url)
                         : BlobUrlRegistry::Get().ResolveEntry(url);
  }
  // The initiator's policies, which a local URL's document takes as they are
  // before any listener runs, as FrameLoadRequest keeps the state of its
  // initiator's policy container, and which a document of a response does not
  // take.
  std::vector<network::ContentSecurityPolicy>
      initiator_content_security_policies;
  if (url.SchemeIs(url::kAboutScheme) || url.SchemeIs(url::kDataScheme) ||
      url.SchemeIsBlob()) {
    initiator_content_security_policies = origin_window.GetDocument()
                                              .GetContentSecurityPolicy()
                                              ->GetParsedPolicies();
  }
  // The navigate event, which may cancel the navigation, or intercept it,
  // which makes it one within the document, committed already. It fires only
  // where the window that starts the navigation can reach the frame's, as
  // FrameLoader::StartNavigation() has it, so a frame's document of another
  // origin or agent cluster hears nothing of its parent's navigation.
  if (request.navigation_policy == NavigationPolicy::kCurrentTab &&
      (!request.origin_window ||
       Window::CanAccess(*request.origin_window, window))) {
    Navigation::NavigateParams params;
    params.url = url;
    params.load_type = type;
    params.source_element = request.source_element;
    params.user_initiated = request.from_trusted_event;
    if (window.Navigation()->DispatchNavigateEvent(params) !=
        Navigation::DispatchResult::kContinue) {
      return;
    }
  }
  // A navigation that the frame's parent starts reserves the frame's element
  // a quota of fetchLater() for the URL's origin, an opaque one where the
  // element's sandbox withholds the origin, as FrameLoader::StartNavigation()
  // has HTMLFrameOwnerElement::UpdateDeferredFetchPolicy() do.
  if (frame && frame->Owner() && request.origin_window &&
      request.origin_window->GetFrame() == frame->Parent()) {
    url::Origin to_origin = url::Origin::Create(url);
    if ((frame->Owner()->GetSandboxFlags() & SandboxFlags::kOrigin) !=
        SandboxFlags::kNone) {
      to_origin = to_origin.DeriveNewOpaqueOrigin();
    }
    frame->Owner()->SetDeferredFetchPolicy(
        DeferredFetchPolicyOnNavigation(*frame, to_origin));
  }
  // It uses up the activation of the page that it leaves, which has started
  // it already.
  if (frame && !frame->Parent() && window.GetFrame() == frame) {
    window.GetFrame()->ConsumeTransientUserActivation();
  }
  if (request.navigation_policy != NavigationPolicy::kCurrentTab) {
    FrameLoadRequest load = request;
    load.user_gesture = user_gesture;
    OpenUrl(window, load);
    return;
  }
  if (!window.GetNavigationClient() || !window.HasContext()) {
    return;
  }
  // RenderFrameImpl::BeginNavigation(): beforeunload, at the document and at
  // its frames', which lets it go on, then the document stops loading, as
  // CancelProvisionalLoaderForNewNavigation() aborts it, and the browser hears
  // of the navigation. A beforeunload listener that removed the frame, or the
  // initiator's, took the navigation with it.
  if (!DispatchBeforeUnloadEvents(window)) {
    return;
  }
  NavigationClient* const client = window.GetNavigationClient();
  if (!client || !window.HasContext() || !origin_window.HasContext()) {
    return;
  }
  // Aborting the document fires its readystatechange, whose listener may do
  // the same.
  document.Abort();
  if (window.GetNavigationClient() != client || !window.HasContext() ||
      !origin_window.HasContext()) {
    return;
  }
  // CancelProvisionalLoaderForNewNavigation(): a form submission planned for
  // the frame does not take precedence over this navigation.
  window.CancelFormSubmission();
  NavigationRequest navigation;
  navigation.url = url;
  // NavigateFromFrameProxy() filters out the gesture of one that a document of
  // another process starts, so that the new document does not hear of it.
  navigation.user_gesture = user_gesture;
  navigation.user_activation =
      user_gesture && (request.loads_new_window ||
                       !IsOfAnotherProcess(request.origin_window, window));
  navigation.reload = type == FrameLoadType::kReload;
  navigation.replace = type == FrameLoadType::kReplaceCurrentItem;
  navigation.initiator_referrer_policy =
      origin_window.GetDocument().GetReferrerPolicy();
  // No policy, which Blink resolves to its default, is not one set since.
  navigation.referrer_policy =
      referrer_policy == FetchReferrerPolicy::kDefault &&
              navigation.initiator_referrer_policy !=
                  FetchReferrerPolicy::kDefault
          ? FetchReferrerPolicy::kStrictOriginWhenCrossOrigin
          : referrer_policy;
  navigation.initiator = origin_window.DocumentId();
  navigation.initiator_origin = origin_window.GetSecurityOrigin();
  navigation.initiator_url = GURL(origin_window.GetDocument().UrlForBinding());
  navigation.initiator_base_url = origin_window.GetDocument().BaseUrl();
  navigation.initiator_cookie_url = origin_window.GetDocument().CookieUrl();
  navigation.initiator_referrer = referrer;
  navigation.names_referrer =
      referrer != OutgoingReferrer(origin_window) &&
      (referrer.is_empty() ||
       navigation.initiator_origin.IsSameOriginWith(referrer));
  navigation.initiator_in_sandboxed_process =
      origin_window.GetDocument().IsInSandboxedProcess();
  navigation.initiator_content_security_policies =
      std::move(initiator_content_security_policies);
  navigation.initiator_embedder_policy_isolates =
      origin_window.GetDocument().EmbedderPolicyIsolates();
  navigation.initiator_isolated_by_document_policy =
      origin_window.IsolatedByDocumentPolicy();
  navigation.initiator_coop_suppresses_openers =
      PolicyContainerCoopSuppressesOpeners(origin_window);
  navigation.blob_url_resolved = url.SchemeIsBlob();
  navigation.blob_url_entry = std::move(blob_url_entry);
  navigation.post_body = request.post_body;
  navigation.post_content_type = request.post_content_type;
  navigation.form_submission = is_form_submission;
  navigation.hyperlink = request.reason == ClientNavigationReason::kAnchorClick;
  navigation.from_another_process =
      IsOfAnotherProcess(request.origin_window, window);
  if (IsClientRedirect(window, request, type)) {
    navigation.client_redirect_url = GURL(document.UrlForBinding());
  }
  navigation.source_location = source_location;
  // NavigationRequest::CheckContentSecurityPolicy() of a navigation to a URL
  // that is neither HTTP nor HTTPS, as Chrome's browser checks it here, where
  // it hears of it: a data: or blob: URL, which the Page answers itself, or
  // one of a scheme that the Page loads nothing of. The library checks an
  // HTTP or HTTPS one, and no about: URL has a check. A refused form's
  // submission goes nowhere, as the browser drops it: the frame's ongoing
  // Navigation API navigation stays ongoing until something else aborts it,
  // as Blink's DidDropNavigation() leaves it, and the frame hears that the
  // navigation was dropped.
  if (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIs(url::kAboutScheme)) {
    if (const Window* const parent = ParentWindowOf(window)) {
      navigation.parent_content_security_policies =
          parent->GetDocument().GetContentSecurityPolicy()->GetParsedPolicies();
    }
    const NavigationCspResult result = CheckLocalNavigationCsp(
        window, origin_window, url, is_form_submission, source_location,
        navigation.parent_content_security_policies.value_or(
            std::vector<network::ContentSecurityPolicy>()));
    if (result == NavigationCspResult::kAborted) {
      if (window.GetNavigationClient() == client) {
        // CancelClientNavigation(), for a navigation that the frame started.
        if (!navigation.from_another_process) {
          window.Navigation()->DidDropNavigation();
        }
        client->DidDropNavigation();
      }
      return;
    }
    navigation.blocked_by_csp = result == NavigationCspResult::kBlocked;
  }
  client->BeginNavigation(navigation);
}

bool AllowsNavigationStart(const Window& window,
                           const Window& origin_window,
                           const NavigationRequest& request) {
  const Window* const parent = ParentWindowOf(window);
  if (parent) {
    const GURL parent_url(parent->GetDocument().UrlForBinding());
    if (IsBlockedCredentialedSubresource(request.url, UserInfoOf(parent_url),
                                         url::Origin::Create(parent_url))) {
      return false;
    }
  }
  const NavigationCsp csp =
      NavigationCspOf(window, origin_window, request.form_submission,
                      parent ? parent->GetDocument()
                                   .GetContentSecurityPolicy()
                                   ->GetParsedPolicies()
                             : std::vector<network::ContentSecurityPolicy>());
  return (!csp.initiator && !csp.parent) ||
         CheckNavigationCsp(csp, request.url, request.url,
                            /*has_followed_redirect=*/false,
                            /*url_upgraded_after_redirect=*/false,
                            /*is_response_check=*/false)
                 .result == NavigationCspResult::kAllowed;
}

bool AllowsLocalNavigationResponse(const Window& window,
                                   const NavigationRequest& request) {
  const Window* const parent = ParentWindowOf(window);
  if (!parent || !request.parent_content_security_policies) {
    return true;
  }
  NavigationCsp csp;
  csp.parent = NavigationCspDocumentOf(
      *parent, kParent, *request.parent_content_security_policies);
  csp.source_location = request.source_location;
  NavigationCspCheck check = CheckNavigationCsp(
      csp, request.url, request.url, /*has_followed_redirect=*/false,
      /*url_upgraded_after_redirect=*/false, /*is_response_check=*/true);
  ReportBrowserViolations(check.violations, /*initiator=*/nullptr, parent);
  return check.result == NavigationCspResult::kAllowed;
}

FrameLoadRequest ResourceRequestForReload(Window& window) {
  FrameLoadRequest request;
  request.url = GURL(window.GetDocument().UrlForBinding());
  request.reason = ClientNavigationReason::kReload;
  if (const HistoryItem* const item = window.CurrentHistoryItem();
      item && item->form_data) {
    request.url = item->url;
    request.post_body = item->form_data->as_string();
    request.post_content_type = item->form_content_type;
  }
  return request;
}

bool CanProceedWithNavigation(Window& window) {
  return RateLimiterOf(window).CanProceed(window);
}

void AddStateObject(Window& window,
                    scoped_refptr<const SharedSerializedScriptValue> state,
                    const std::optional<std::u16string>& url,
                    FrameLoadType type,
                    bindings::ExceptionState& exception_state) {
  Document& document = window.GetDocument();
  // The window's Url(), which is null for a document that has no URL, so that
  // no URL can be its state's, and the message names none.
  const GURL document_url =
      document.UrlIsNull() ? GURL() : GURL(document.UrlForBinding());
  // History::UrlForState(): the document's URL for none or "", and otherwise
  // the URL resolved against the document's base URL, as KURL(base, url) does.
  GURL full_url = document_url;
  std::string shown = document_url.possibly_invalid_spec();
  if (url && !url->empty()) {
    const ResolvedURL resolved(ResolvedURL(base::UTF8ToUTF16(
                                   document.BaseUrl().possibly_invalid_spec())),
                               *url);
    shown = base::UTF16ToUTF8(resolved.GetString());
    full_url = GURL(shown);
  }
  if (!CanChangeToUrlForHistoryApi(full_url, document.GetOrigin(),
                                   document_url)) {
    exception_state.ThrowDOMException(
        "SecurityError",
        base::StrCat({"A history state object with URL '", Elided(shown),
                      "' cannot be created in a document with origin '",
                      base::UTF16ToUTF8(window.Origin()), "' and URL '",
                      Elided(document_url), "'."}));
    return;
  }
  if (!CanProceedWithNavigation(window)) {
    return;
  }
  Navigation::NavigateParams params;
  params.url = full_url;
  params.history_api = true;
  params.load_type = type;
  params.state_object = state;
  if (window.Navigation()->DispatchNavigateEvent(params) !=
      Navigation::DispatchResult::kContinue) {
    return;
  }
  UpdateForSameDocumentNavigation(window, full_url, /*history_item=*/nullptr,
                                  SameDocumentNavigationType::kHistoryApi,
                                  std::move(state), type,
                                  /*fire_popstate=*/false);
}

void UpdateForSameDocumentNavigation(
    Window& window,
    const GURL& url,
    const HistoryItem* history_item,
    SameDocumentNavigationType navigation_type,
    scoped_refptr<const SharedSerializedScriptValue> state,
    FrameLoadType type,
    bool fire_popstate) {
  Document& document = window.GetDocument();
  // Whether the frame loads, or the Navigation API holds its progress, in
  // which case its progress neither starts nor completes for the navigation,
  // as Blink's was_loading has it.
  const bool was_loading = !window.GetFrame() ||
                           window.GetFrame()->IsLoading() ||
                           window.Navigation()->HoldsProgress();
  // A new entry of the initial about:blank, or of the one that the first
  // navigation committed at once, replaces it, until document.open() opens
  // it, as the HTML Standard's URL and history update steps have it for a
  // document whose "is initial about:blank" is true.
  if (type == FrameLoadType::kStandard && document.IsOnInitialEmptyDocument()) {
    type = FrameLoadType::kReplaceCurrentItem;
  }
  // As Blink's is_history_api_or_app_history_navigation: pushState(),
  // replaceState() and an intercepted navigation make the document's method
  // GET, and a fragment's navigation or a traversal keeps its POST.
  if (navigation_type != SameDocumentNavigationType::kFragment) {
    document.SetLoaderPost(nullptr, std::string());
  }
  HistoryItem item;
  if (type == FrameLoadType::kBackForward && history_item) {
    item = *history_item;
    // The entry's state comes anew, as Blink reads the entry's state from the
    // browser's PageState for each traversal, so that history.state gives an
    // object of its own, not one that a script changed before it left.
    if (item.state) {
      item.state =
          base::MakeRefCounted<SharedSerializedScriptValue>(item.state->data);
    }
  } else {
    // As Blink's is_history_api_or_app_history_navigation: an intercepted
    // navigation is one of the history API, whose entry takes no Navigation
    // API state from the one before and has the classic state it gives, none
    // but that of pushState() or replaceState().
    const bool fragment =
        navigation_type == SameDocumentNavigationType::kFragment;
    item =
        HistoryItem::ForCommit(window.CurrentHistoryItem(), url, type,
                               fragment ? HistoryNavigationType::kFragment
                                        : HistoryNavigationType::kHistoryApi);
    if (!fragment) {
      item.state = std::move(state);
    }
    // A new entry protects its URL as the document's policy did when it
    // committed, which a meta element's later policy does not change.
    item.protect_url_in_navigation_api = document.ProtectsUrlInNavigationApi();
  }
  // SetHistoryItemStateForCommit(): the entry, a traversal's too, takes the
  // document's POST, if it has one.
  item.form_data = document.LoaderPostBody();
  item.form_content_type = document.LoaderPostContentType();
  window.SetCurrentHistoryItem(item);
  // SetHistoryItemStateForCommit(): the loader has the entry now, even the
  // initial about:blank's, which a reload then reloads.
  document.SetLoaderHasHistoryItem();
  document.SetUrlKeepingOrigin(base::UTF8ToUTF16(url.spec()));
  if (NavigationClient* const client = window.GetNavigationClient()) {
    client->DidCommitSameDocumentNavigation(item, type);
  }
  // ProgressTracker::ProgressCompleted() tells the browser of the icons
  // again, but for an intercepted navigation, whose progress completes as it
  // finishes (NavigateEvent::ReactDone()).
  if (!was_loading &&
      navigation_type != SameDocumentNavigationType::kNavigationApiIntercept) {
    document.UpdateFaviconURL();
  }
  window.Navigation()->UpdateForNavigation(item, type);
  if (!fire_popstate || !window.HasContext()) {
    return;
  }
  if (NavigationScroll* const scroll = document.ExistingNavigationScroll()) {
    scroll->ForgetScrollsByUser();
  }
  // A traversal's popstate has the entry's state, the object that
  // history.state gives, and one to a fragment null.
  PopStateEvent* const popstate = PopStateEvent::CreateForHistory(
      history_item ? item.state : nullptr, window.History());
  window.DispatchEvent(popstate);
}

bool CommitSameDocumentHistoryNavigation(Window& window,
                                         const HistoryItem& item) {
  // An entry that the document is at already fires nothing.
  const HistoryItem* const current = window.CurrentHistoryItem();
  if (current && current->item_sequence_number == item.item_sequence_number) {
    return true;
  }
  Navigation::NavigateParams params;
  params.url = item.url;
  params.fragment = true;
  params.load_type = FrameLoadType::kBackForward;
  params.destination_item = &item;
  switch (window.Navigation()->DispatchNavigateEvent(params)) {
    case Navigation::DispatchResult::kAbort:
      return false;
    case Navigation::DispatchResult::kIntercept:
      return true;
    case Navigation::DispatchResult::kContinue:
      break;
  }
  Document& document = window.GetDocument();
  document.EnsureNavigationScroll().SaveScrollState();
  MaybeEnqueueHashChange(window, item.url, GURL(document.UrlForBinding()));
  // The events may change the entry, so what it says now counts.
  const std::optional<HistoryItem::ViewState> view_state = item.view_state;
  const ScrollRestorationType scroll_restoration = item.scroll_restoration;
  UpdateForSameDocumentNavigation(
      window, item.url, &item, SameDocumentNavigationType::kFragment,
      /*state=*/nullptr, FrameLoadType::kBackForward,
      /*fire_popstate=*/true);
  if (window.HasContext()) {
    document.EnsureNavigationScroll().ProcessScrollForSameDocumentNavigation(
        item.url, FrameLoadType::kBackForward, view_state, scroll_restoration);
  }
  return true;
}

}  // namespace mitto
