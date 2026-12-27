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
// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The window's open(), as Blink's LocalDOMWindow::open() runs it. A target that
// names a frame navigates it, and any other asks for a new window, which
// Chrome's pop-up blocker refuses, since no user ever activates a Page, unless
// the Session allows pop-ups: where it refuses, no window opens, open() gives
// null, and the console says nothing, as in Chrome.
//
// Upstream: third_party/blink/renderer/core/frame/local_dom_window.cc
// Upstream: third_party/blink/renderer/core/page/create_window.cc
// Upstream: content/renderer/render_frame_impl.cc

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/create_window.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/window.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace mitto {

namespace {

// What window.open() takes of GetWindowFeaturesFromString(): its opener and
// referrer, and the window container that Chrome's pop-up blocker passes
// over, whose other features only change a new window.
bool IsSameSite(const url::Origin& a, const url::Origin& b) {
  return a.IsSameOriginWith(b) ||
         (!a.opaque() && !b.opaque() && a.scheme() == b.scheme() &&
          net::registry_controlled_domains::SameDomainOrHost(
              a, b,
              net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES));
}

// Whether `target` names a frame by where it is, which open() gives back
// whatever the features.
bool IsKeyword(const std::u16string& target) {
  return base::EqualsCaseInsensitiveASCII(target, u"_top") ||
         base::EqualsCaseInsensitiveASCII(target, u"_parent") ||
         base::EqualsCaseInsensitiveASCII(target, u"_self");
}

}  // namespace

Window* Window::Open(const std::u16string& url,
                     const std::u16string& target,
                     const std::u16string& features,
                     bindings::ExceptionState& exception_state) {
  // A window that its frame no longer shows opens nothing, nor does a script
  // of one, the entered window's.
  Window* const entered = Entered();
  if (!HasContext() || !entered || !entered->HasContext() ||
      !entered->HasDocument()) {
    return nullptr;
  }
  mitto::Document& document = entered->GetDocument();
  GURL completed;
  if (!url.empty()) {
    completed = document.CompleteUrl(url);
    if (!completed.is_valid()) {
      const ResolvedURL resolved(
          ResolvedURL(base::UTF8ToUTF16(document.BaseUrl().spec())), url);
      exception_state.ThrowDOMException(
          "SyntaxError",
          base::StrCat({"Unable to open a window with invalid URL '",
                        base::UTF16ToUTF8(resolved.GetString()), "'.\n"}));
      return nullptr;
    }
  }
  WindowFeatures window_features = GetWindowFeaturesFromString(features);
  // A blob: URL of another site than the storage key's top-level one, the
  // top-level page's, or an opaque document's own, takes no opener.
  if (completed.SchemeIsBlob() && frame_) {
    const url::Origin origin = entered->GetSecurityOrigin();
    if (!IsSameSite(BlobUrlRegistry::Get().OriginOf(completed),
                    origin.opaque()
                        ? origin
                        : frame_->Top().DomWindow()->GetSecurityOrigin())) {
      window_features.noopener = true;
    }
  }
  // Of the frame of either window, before a new window uses it up.
  const bool user_gesture = HasUserGesture(*entered) || HasUserGesture(*this);
  // An empty target is _blank. The Page program's own window has no frame, and
  // names itself alone.
  FrameForNavigation result;
  Window* opened = nullptr;
  if (frame_) {
    // WindowFeaturesToContainerType().
    const WindowContainerType container_type =
        !window_features.background  ? WindowContainerType::kNormal
        : window_features.persistent ? WindowContainerType::kPersistent
                                     : WindowContainerType::kBackground;
    result = FindOrCreateFrameForNavigation(
        *frame_, target.empty() ? std::u16string_view(u"_blank") : target,
        completed, window_features, container_type);
    opened = result.frame ? result.frame->DomWindow() : nullptr;
  } else if (IsKeyword(target)) {
    opened = this;
  }
  if (!opened) {
    return nullptr;
  }
  // A frame that is there is navigated, but not to an empty URL, with no
  // reason, so that a document that loads does not replace its entry for it.
  // A new window is navigated whatever its URL, an empty one as about:blank,
  // which its initial about:blank commits at once.
  if (!url.empty() || result.new_window) {
    FrameLoadRequest request;
    request.url = url.empty() ? GURL(url::kAboutBlankURL) : completed;
    request.reason = ClientNavigationReason::kNone;
    request.origin_window = entered;
    request.user_gesture = user_gesture;
    if (window_features.noreferrer) {
      request.referrer_policy = FetchReferrerPolicy::kNoReferrer;
    }
    if (result.new_window && !result.frame->Opener()) {
      LoadWindowWithNoOpener(*opened, request);
    } else {
      Navigate(*opened, request, FrameLoadType::kStandard);
    }
  }
  Frame* const frame = result.frame;
  if (IsKeyword(target) || !frame) {
    return frame ? frame->DomWindow() : opened;
  }
  // A window that has no opener, which Chrome's browser opens, as it does
  // one that a credentialless document opens, is none that the opener's
  // renderer has.
  if (window_features.noopener || (result.new_window && !frame->Opener())) {
    return nullptr;
  }
  // A new window has the opener from the start, and one that a name found
  // takes it now.
  if (!result.new_window) {
    frame->SetOpener(frame_);
  }
  return frame->DomWindow();
}

}  // namespace mitto
