// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008 Google Inc.
// Copyright (C) 2006, 2007, 2009, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2012, Samsung Electronics. All rights reserved.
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
// Copyright (C) 2006, 2007, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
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
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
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
//
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/frame_navigation.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/create_window.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/origin.h"
#include "url/url_canon.h"
#include "url/url_constants.h"
#include "url/url_util.h"

namespace mitto {

namespace {

// LocalFrame::PrintNavigationErrorMessage(). A frame of another process is
// known by its origin alone.
void PrintNavigationErrorMessage(Window& window,
                                 Window& target,
                                 std::string_view reason) {
  window.AddConsoleMessage(
      ConsoleLevel::kError,
      base::StrCat(
          {"Unsafe attempt to initiate navigation for frame ",
           IsInSameProcess(window.Process(), target.Process())
               ? base::StrCat(
                     {"with URL '",
                      base::UTF16ToUTF8(target.GetDocument().UrlForBinding())})
               : base::StrCat(
                     {"with origin '", target.GetSecurityOrigin().Serialize()}),
           "' from frame with URL '",
           base::UTF16ToUTF8(window.GetDocument().UrlForBinding()), "'. ",
           reason, "\n"}));
}

// CanAccessAncestor(): whether `window`'s origin may access that of `target`
// or of one of its ancestors.
bool CanAccessAncestor(const Window& window, const Frame& target) {
  for (const Frame* frame = &target; frame; frame = frame->Parent()) {
    if (Window::CanAccessFrame(window, *frame->DomWindow())) {
      return true;
    }
  }
  return false;
}

// network_utils::GetDomainAndRegistry() with private registries.
std::string DomainOf(std::string_view host) {
  return net::registry_controlled_domains::GetDomainAndRegistry(
      host, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
}

// The first of `root` and the frames under it, in tree order, that `found`
// takes, or null.
template <typename Found>
Frame* FindUnder(Frame& root, const Found& found) {
  std::vector<Frame*> pending = {&root};
  while (!pending.empty()) {
    Frame* const frame = pending.back();
    pending.pop_back();
    if (found(*frame)) {
      return frame;
    }
    for (size_t index = frame->ChildCount(); index > 0; --index) {
      pending.push_back(frame->ChildAt(index - 1));
    }
  }
  return nullptr;
}

// DismissalTypeToString().
std::string_view PageDismissalTypeName(Document::PageDismissalType type) {
  switch (type) {
    case Document::PageDismissalType::kBeforeUnloadDismissal:
      return "beforeunload";
    case Document::PageDismissalType::kPageHideDismissal:
      return "pagehide";
    case Document::PageDismissalType::kUnloadVisibilityChangeDismissal:
      return "visibilitychange";
    case Document::PageDismissalType::kUnloadDismissal:
      return "unload";
    case Document::PageDismissalType::kNoDismissal:
      break;
  }
  NOTREACHED();
}

// FrameTree::FindFrameForNavigationInternal(): the frame that `name` names, or
// null for none.
Frame* FindFrame(Frame& source, std::u16string_view name, const GURL& url) {
  if (name.empty() || base::EqualsCaseInsensitiveASCII(name, u"_self")) {
    return &source;
  }
  if (base::EqualsCaseInsensitiveASCII(name, u"_top")) {
    return &source.Top();
  }
  if (base::EqualsCaseInsensitiveASCII(name, u"_parent")) {
    return source.Parent() ? source.Parent() : &source;
  }
  if (base::EqualsCaseInsensitiveASCII(name, u"_blank")) {
    return nullptr;
  }
  // Its own frames first, then the rest of the tree.
  if (Frame* const under = FindUnder(source, [&](Frame& frame) {
        return frame.Name() == name && CanNavigate(source, frame, url);
      })) {
    return under;
  }
  if (Frame* const in_tree = FindUnder(source.Top(), [&](Frame& frame) {
        return frame.Name() == name && !frame.IsDescendantOf(source) &&
               CanNavigate(source, frame, url);
      })) {
    return in_tree;
  }
  // Then the trees of the other windows of its browsing context group, but
  // those that close, as Blink searches its related pages.
  for (Frame* const top : source.RelatedPages()) {
    if (Frame* const found = FindUnder(*top, [&](Frame& frame) {
          return frame.Name() == name && CanNavigate(source, frame, url);
        })) {
      return found;
    }
  }
  return nullptr;
}

}  // namespace

bool CanNavigate(Frame& source, Frame& target, const GURL& url) {
  if (&target == &source) {
    return true;
  }
  Window& window = *source.DomWindow();
  Window& target_window = *target.DomWindow();
  const url::Origin target_origin = target_window.GetSecurityOrigin();
  const auto refuse = [&](std::string_view reason) {
    PrintNavigationErrorMessage(window, target_window, reason);
    return false;
  };
  if (url.SchemeIs(url::kJavaScriptScheme) &&
      !Window::CanAccessFrame(window, target_window)) {
    return refuse(
        "The frame attempting navigation must be same-origin with the target "
        "if navigating to a javascript: url");
  }
  const Document& document = window.GetDocument();
  // The source's own top-level frame, and a top-level frame of any window,
  // which another window's frame may navigate as its opener's.
  const bool is_top = &target == &source.Top();
  const bool is_main_frame = !target.Parent();
  if (document.IsSandboxed(SandboxFlags::kNavigation)) {
    if (!is_main_frame && !target.IsDescendantOf(source)) {
      return refuse(
          "The frame attempting navigation is sandboxed, and is therefore "
          "disallowed from navigating its ancestors.");
    }
    // A window that the sandboxed frame did not open, or one that it opened
    // where its sandbox would not have reached the window.
    if (is_main_frame && !is_top &&
        document.IsSandboxed(
            SandboxFlags::kPropagatesToAuxiliaryBrowsingContexts) &&
        (document.IsSandboxed(SandboxFlags::kPopups) ||
         target.Opener() != &source)) {
      return refuse(
          "The frame attempting navigation is sandboxed and is trying to "
          "navigate a popup, but is not the popup's opener and is not set to "
          "propagate sandboxing to popups.");
    }
    if (is_top) {
      if (!document.IsSandboxed(SandboxFlags::kTopNavigation)) {
        // A sandbox gives a document no more than its parent's has.
        return document.CanNavigateTop() ||
               refuse(
                   "The frame attempting to navigate the top-level window is "
                   "cross-origin and either it or one of its ancestors is not "
                   "allowed to navigate the top frame.\n");
      }
      return refuse(
          document.IsSandboxed(SandboxFlags::kTopNavigationByUserActivation)
              ? "The frame attempting navigation of the top-level window is "
                "sandboxed, but the flag of 'allow-top-navigation' or "
                "'allow-top-navigation-by-user-activation' is not set."
              : "The frame attempting navigation of the top-level window is "
                "sandboxed with the 'allow-top-navigation-by-user-activation' "
                "flag, but has no user activation (aka gesture). See "
                "https://www.chromestatus.com/feature/5629582019395584.");
    }
  }
  // A document navigates the frames under it, and more generally a frame that
  // it may access the origin of, or that of an ancestor of it, as
  // SecurityOrigin::CanAccess() has it, which document.domain changes.
  if (CanAccessAncestor(window, target)) {
    return true;
  }
  // A top-level frame, of any window, which opened the document, or which
  // one that the document may navigate opened.
  if (is_main_frame &&
      (source.Opener() == &target ||
       (target.Opener() && CanAccessAncestor(window, *target.Opener())))) {
    return true;
  }
  if (!is_top) {
    return refuse(
        "The frame attempting navigation is neither same-origin with the "
        "target, nor is it the target's parent or opener.");
  }
  // Its own top-level frame, to the frame's own origin, unless
  // document.domain set its domain, or its own site.
  if (target_origin.IsSameOriginWith(url) &&
      !target_window.DomainSeenFrom(window)) {
    return true;
  }
  // Or of its site, the registrable domain of the target's origin-domain as
  // this frame's process sees it, the domain that document.domain set or else
  // its host, which differ for a host that is a public suffix itself.
  const std::string* const target_domain = target_window.DomainSeenFrom(window);
  const std::string domain =
      DomainOf(target_domain ? *target_domain : target_origin.host());
  if (!domain.empty() && domain == DomainOf(url.host()) &&
      target_origin.scheme() == url.scheme()) {
    return true;
  }
  // Or anywhere, where the content setting of the frame's document allows
  // pop-ups and redirects.
  if (source.AllowsPopups()) {
    return true;
  }
  return refuse(
      "The frame attempting navigation is targeting its top-level window, but "
      "is neither same-origin with its target nor has it received a user "
      "gesture. See https://www.chromestatus.com/feature/5851021045661696.");
}

namespace {

// SecurityOrigin::CanDisplay() of what `origin` may show: no URL of the local
// scheme or of one that Chrome's renderer isolates, and no blob: or
// filesystem: URL of another origin.
bool IsDisplayable(const url::Origin& origin, const GURL& url) {
  // The local scheme, and those that Chrome's renderer isolates.
  static constexpr auto kSchemes = std::to_array<std::string_view>(
      {"chrome", "chrome-distiller", "chrome-error", "chrome-native",
       "chrome-search", "devtools", "file", "googlechrome", "view-source"});
  const bool inner = url.SchemeIsBlob() || url.SchemeIsFileSystem();
  const url::Origin url_origin = url.SchemeIsBlob()
                                     ? BlobUrlRegistry::Get().OriginOf(url)
                                     : url::Origin::Create(url);
  return inner ? url_origin.IsSameOriginWith(origin)
               : !std::ranges::contains(kSchemes, url.scheme());
}

}  // namespace

bool CanDisplay(Window& window, const GURL& url) {
  if (url.SchemeIs("google-chrome")) {
    window.AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Not allowed to navigate to direct-launch scheme '",
                      url.scheme(), "' from web contexts."}));
    return false;
  }
  if (IsDisplayable(window.GetSecurityOrigin(), url)) {
    return true;
  }
  window.AddConsoleMessage(
      ConsoleLevel::kError,
      base::StrCat({"Not allowed to load local resource: ", ElidedUrl(url)}));
  return false;
}

bool CanDisplaySubresource(const url::Origin& origin, const GURL& url) {
  return url.SchemeIs("google-chrome") || IsDisplayable(origin, url);
}

std::u16string JavascriptUrlSource(const GURL& url) {
  const std::string_view spec = url.spec();
  url::RawCanonOutputW<1024> decoded;
  url::DecodeUrlEscapeSequences(
      spec.substr(std::string_view(url::kJavaScriptScheme).size() + 1),
      url::DecodeUrlMode::kUtf8OrIsomorphic, &decoded);
  return std::u16string(decoded.view());
}

bool AllowInlineJavascriptUrl(Window& window,
                              std::u16string_view source,
                              Element* element) {
  // Check the CSP of the caller (the "source browsing context") if required,
  // as per https://html.spec.whatwg.org/C/#javascript-protocol.
  return window.GetContentSecurityPolicy()->AllowInline(
      ContentSecurityPolicy::InlineType::kNavigation, element,
      base::StrCat({u"javascript:", source}), std::u16string_view(),
      {.url = window.Url(), .line = 1, .column = 0});
}

bool MayOpenWindow(Frame& opener_frame, const GURL& url) {
  // CreateNewWindow().
  Window& window = *opener_frame.DomWindow();
  if (window.GetDocument().PageDismissalEventBeingDispatched()) {
    return false;
  }
  // A javascript: URL that the new window would run goes through the
  // opener's policies and then its Trusted Types first, as
  // LocalDOMWindow::CheckAndGetJavascriptUrl() has them, which a report or a
  // default policy shows though Chrome's pop-up blocker may then open
  // nothing.
  if (url.SchemeIs(url::kJavaScriptScheme)) {
    const std::u16string script_source = JavascriptUrlSource(url);
    if (!AllowInlineJavascriptUrl(window, script_source, /*element=*/nullptr)) {
      return false;
    }
    const std::optional<std::u16string> source_text =
        TrustedTypesCheckForJavascriptURLinNavigation(script_source, &window);
    if (!source_text || source_text->empty()) {
      return false;
    }
  }
  if (!CanDisplay(window, url)) {
    return false;
  }
  if (window.GetDocument().IsSandboxed(SandboxFlags::kPopups)) {
    window.AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Blocked opening '", ElidedUrl(url),
                      "' in a new window because the request was made in a "
                      "sandboxed frame whose 'allow-popups' permission is not "
                      "set."}));
    return false;
  }
  // A frame that a script took away meanwhile, as a Trusted Types default
  // policy may for a javascript: URL, has no page to ask for a window, as
  // Blink's detached frame has none, which Chrome 157's renderer then crashes
  // on: nothing opens, and its old page is marked for nothing.
  if (window.GetFrame() != &opener_frame) {
    return false;
  }
  // ChromeClient::CanOpenUIElementIfDuringPageDismissal(): no window opens
  // while a document of the opener's page in its process dispatches the
  // events of a page that is left, which says so in its own console, as
  // ChromeClientImpl::ShouldOpenUIElementDuringPageDismissal() has it.
  const RendererProcess process = window.Process();
  Frame* const dismissing = FindUnder(opener_frame.Top(), [&](Frame& frame) {
    Window* const frame_window = frame.DomWindow();
    return frame_window && frame_window->HasDocument() &&
           IsInSameProcess(frame_window->Process(), process) &&
           frame_window->GetDocument().PageDismissalEventBeingDispatched();
  });
  if (dismissing) {
    Window& dismissing_window = *dismissing->DomWindow();
    dismissing_window.AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Blocked popup during ",
                      PageDismissalTypeName(
                          dismissing_window.GetDocument().PageDismissal()),
                      "."}));
    return false;
  }
  return true;
}

Frame* FindFrameForNavigation(Frame& source,
                              std::u16string_view name,
                              const GURL& url,
                              WindowContainerType container_type) {
  if (Frame* const frame = FindFrame(source, name, url)) {
    return CanNavigate(source, *frame, url) ? frame : nullptr;
  }
  if (!MayOpenWindow(source, url)) {
    return nullptr;
  }
  // ChromeContentBrowserClient::CanCreateWindow(): Chrome opens no
  // background window for a page, and its pop-up blocker refuses any other
  // window that no user activation lets open, which a Page never has. A link
  // or a form opens no window yet, a Known Gap, whatever the Session allows.
  if (container_type != WindowContainerType::kBackground) {
    source.AddBlockedPopup();
  }
  return nullptr;
}

FrameForNavigation FindOrCreateFrameForNavigation(
    Frame& source,
    std::u16string_view name,
    const GURL& url,
    const WindowFeatures& features,
    WindowContainerType container_type) {
  if (Frame* const frame = FindFrame(source, name, url)) {
    return {.frame = CanNavigate(source, *frame, url) ? frame : nullptr};
  }
  Frame* const frame =
      CreateNewWindow(source, url, name, features, container_type);
  return {.frame = frame, .new_window = frame != nullptr};
}

}  // namespace mitto
