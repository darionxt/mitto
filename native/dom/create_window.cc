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
// Copyright 2012 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/page/create_window.cc
// Upstream: content/browser/web_contents/web_contents_impl.cc
// Upstream: content/renderer/render_frame_impl.cc
// Upstream: content/browser/renderer_host/render_frame_host_impl.cc
// Upstream: content/browser/renderer_host/navigation_request.cc

#include "mitto/dom/create_window.h"

#include <stddef.h>

#include <algorithm>
#include <string>

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/navigation_policy.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/window.h"
#include "url/url_constants.h"

namespace mitto {

namespace {

// Though some count \t and \v as white space, Blink parts the features at
// these alone, as Win IE did.
bool IsWindowFeaturesSeparator(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '=' ||
         c == ',' || c == '\f';
}

bool IsSpaceOrNewline(char16_t c) {
  return (c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x205f ||
         c == 0x3000;
}

// StringToInt() with NumberParsingOptions::Loose(): the number that starts the
// value, past any white space, or 0 for none or one too large.
int LooseNumber(std::u16string_view value) {
  std::u16string digits(value);
  digits.erase(
      0, std::ranges::find_if_not(digits, IsSpaceOrNewline) - digits.begin());
  size_t end = digits.starts_with(u'-') || digits.starts_with(u'+') ? 1 : 0;
  while (end < digits.size() && base::IsAsciiDigit(digits[end])) {
    ++end;
  }
  digits.resize(end);
  int number = 0;
  return base::StringToInt(digits, &number) ? number : 0;
}

}  // namespace

WindowFeatures GetWindowFeaturesFromString(std::u16string_view features) {
  WindowFeatures window_features;
  // The HTML Standard's tokenize the features argument.
  if (features.empty()) {
    return window_features;
  }
  bool ui_features_were_disabled = false;
  bool menu_bar = true;
  bool status_bar = true;
  bool tool_bar = true;
  bool scrollbars = true;
  bool resizable = true;
  enum class PopupState { kUnknown, kPopup, kWindow };
  PopupState popup_state = PopupState::kUnknown;
  const std::u16string buffer = base::ToLowerASCII(features);
  const size_t length = buffer.size();
  for (size_t i = 0; i < length;) {
    // The key, past the separators before it.
    while (i < length && IsWindowFeaturesSeparator(buffer[i])) {
      ++i;
    }
    const size_t key_begin = i;
    while (i < length && !IsWindowFeaturesSeparator(buffer[i])) {
      ++i;
    }
    const size_t key_end = i;
    // The separators past the key, but for '=', and none past a ','.
    while (i < length && buffer[i] != '=') {
      if (buffer[i] == ',' || !IsWindowFeaturesSeparator(buffer[i])) {
        break;
      }
      ++i;
    }
    size_t value_begin = i;
    size_t value_end = i;
    if (i < length && IsWindowFeaturesSeparator(buffer[i])) {
      while (i < length && IsWindowFeaturesSeparator(buffer[i])) {
        if (buffer[i] == ',') {
          break;
        }
        ++i;
      }
      value_begin = i;
      while (i < length && !IsWindowFeaturesSeparator(buffer[i])) {
        ++i;
      }
      value_end = i;
    }
    if (key_begin == key_end) {
      continue;
    }
    const std::u16string_view key =
        std::u16string_view(buffer).substr(key_begin, key_end - key_begin);
    const std::u16string_view value_string =
        std::u16string_view(buffer).substr(value_begin,
                                           value_end - value_begin);
    // A key with no value is short for key=yes.
    const int value = value_string.empty() || value_string == u"yes" ||
                              value_string == u"true"
                          ? 1
                          : LooseNumber(value_string);
    // Any key but these turns the bars off, which the keys after it may turn
    // on again. attributionsrc is one of them, as WindowOpenAttributionSrc is
    // enabled, and opener is not, as RelOpenerBcgDependencyHint is not.
    if (!ui_features_were_disabled && key != u"noopener" &&
        key != u"noreferrer" && key != u"attributionsrc") {
      ui_features_were_disabled = true;
      menu_bar = false;
      status_bar = false;
      tool_bar = false;
      scrollbars = false;
    }
    // The size and place go nowhere, a Known Gap.
    if (key == u"popup") {
      popup_state = value ? PopupState::kPopup : PopupState::kWindow;
    } else if (key == u"menubar") {
      menu_bar = value;
    } else if (key == u"toolbar" || key == u"location") {
      tool_bar |= static_cast<bool>(value);
    } else if (key == u"status") {
      status_bar = value;
    } else if (key == u"scrollbars") {
      scrollbars = value;
    } else if (key == u"resizable") {
      resizable = value;
    } else if (key == u"noopener") {
      window_features.noopener = value;
    } else if (key == u"noreferrer") {
      window_features.noreferrer = value;
    } else if (key == u"background") {
      window_features.background = true;
    } else if (key == u"persistent") {
      window_features.persistent = true;
    }
  }
  window_features.is_popup = popup_state == PopupState::kPopup;
  if (popup_state == PopupState::kUnknown) {
    window_features.is_popup =
        !tool_bar || !menu_bar || !scrollbars || !status_bar || !resizable;
  }
  if (window_features.noreferrer) {
    window_features.noopener = true;
  }
  return window_features;
}

Frame* CreateNewWindow(Frame& opener_frame,
                       const GURL& url,
                       std::u16string_view name,
                       const WindowFeatures& features,
                       WindowContainerType container_type) {
  if (!MayOpenWindow(opener_frame, url)) {
    return nullptr;
  }
  // ChromeContentBrowserClient::CanCreateWindow(): Chrome opens no
  // background window for a page, and its pop-up blocker refuses any other
  // window that no user activation lets open, unless the Session allows
  // pop-ups.
  if (container_type == WindowContainerType::kBackground) {
    return nullptr;
  }
  const SandboxFlags opener_sandbox =
      opener_frame.DomWindow()->GetDocument().GetSandboxFlags();
  NewWindowParams params;
  // ChromeClientImpl::CreateWindow() names a window for _blank nothing.
  if (!base::EqualsCaseInsensitiveASCII(name, u"_blank")) {
    params.name = std::u16string(name);
  }
  params.noopener = features.noopener;
  params.user_gesture = opener_frame.HasTransientUserActivation();
  // RenderFrameHostImpl::CreateNewWindow(): Chrome's browser opens a window
  // that a credentialless document opens with no opener and no name, as one
  // that noopener asks for, though its renderer copied its sessionStorage.
  const bool credentialless =
      opener_frame.DomWindow()->GetDocument().InCredentiallessPartition();
  // And CoopSuppressOpener(): one that a document opens which is not of the
  // origin of its top-level document, whose COOP is "same-origin".
  // IsOpenerSameOriginFrame() compares the two origins, opaque ones by their
  // nonces.
  const Document& top_document = opener_frame.Top().DomWindow()->GetDocument();
  const bool same_origin_with_top =
      opener_frame.DomWindow()->GetSecurityOrigin() ==
      opener_frame.Top().DomWindow()->GetSecurityOrigin();
  const bool coop_suppressed =
      top_document.CoopSuppressesOpeners() && !same_origin_with_top;
  params.opener_suppressed =
      features.noopener || credentialless || coop_suppressed;
  if (credentialless || coop_suppressed) {
    params.name.clear();
  }
  // A window that Chrome's browser opens for no opener is a tab or a popup
  // as its browser decides, which Blink's page has no features of: its bars
  // are visible.
  params.popup = features.is_popup && !params.opener_suppressed;
  params.sandbox_flags =
      (opener_sandbox & SandboxFlags::kPropagatesToAuxiliaryBrowsingContexts) !=
              SandboxFlags::kNone
          ? opener_sandbox
          : SandboxFlags::kNone;
  Frame* const frame = opener_frame.CreateNewWindow(params);
  if (!frame) {
    opener_frame.AddBlockedPopup();
    return nullptr;
  }
  // The initial about:blank of a window with an opener takes the opener's
  // policy container.
  if (!params.opener_suppressed) {
    frame->DomWindow()->GetDocument().SetCoopSuppressesOpeners(
        PolicyContainerCoopSuppressesOpeners(*opener_frame.DomWindow()));
  }
  return frame;
}

bool PolicyContainerCoopSuppressesOpeners(const Window& window) {
  Frame* const frame = window.GetFrame();
  if (!frame) {
    return false;
  }
  const Window& top = *frame->Top().DomWindow();
  return window.GetSecurityOrigin() == top.GetSecurityOrigin() &&
         top.GetDocument().CoopSuppressesOpeners();
}

void OpenUrl(Window& window, const FrameLoadRequest& request) {
  Frame* const frame = window.GetFrame();
  if (!frame) {
    return;
  }
  switch (request.navigation_policy) {
    case NavigationPolicy::kCurrentTab:
      NOTREACHED();
    // Chrome hands the URL to its download manager, and shows it beside the
    // page: Known Gaps.
    case NavigationPolicy::kDownload:
    case NavigationPolicy::kSplitView:
      return;
    case NavigationPolicy::kNewBackgroundTab:
    case NavigationPolicy::kNewForegroundTab:
    case NavigationPolicy::kNewWindow:
      break;
  }
  // DataUrlNavigationThrottle and BlockedSchemeNavigationThrottle: the browser
  // shows neither at the top level.
  if (request.url.SchemeIs(url::kDataScheme) ||
      request.url.SchemeIsFileSystem()) {
    return;
  }
  // WebContentsImpl::OpenURL(): a tab with no opener, no name and none of the
  // initiator's sandbox and sessionStorage, whatever its rel says.
  NewWindowParams params;
  params.noopener = true;
  params.opener_suppressed = true;
  params.user_gesture = request.user_gesture;
  Frame* const opened = frame->CreateNewWindow(params);
  if (!opened) {
    frame->AddBlockedPopup();
    return;
  }
  FrameLoadRequest load = request;
  load.navigation_policy = NavigationPolicy::kCurrentTab;
  LoadWindowWithNoOpener(*opened->DomWindow(), load);
}

void LoadWindowWithNoOpener(Window& window, const FrameLoadRequest& request) {
  FrameLoadRequest load = request;
  load.loads_new_window = true;
  if (request.url.SchemeIs(url::kJavaScriptScheme)) {
    load.url = GURL(url::kAboutBlankURL);
    load.post_body.reset();
    load.post_content_type.clear();
  }
  Navigate(window, load, FrameLoadType::kStandard);
}

}  // namespace mitto
