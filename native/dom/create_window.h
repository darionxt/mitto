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
// What window.open()'s features ask of the window that it opens, the checks
// that Blink makes of a new window before it asks its browser for one, and the
// load that Chrome's browser starts in a new window with no opener.
//
// Upstream: third_party/blink/renderer/core/page/create_window.cc
// Upstream: content/browser/web_contents/web_contents_impl.cc
// Upstream: content/renderer/render_frame_impl.cc
// Upstream: chrome/browser/ui/browser.cc
// Upstream: content/browser/renderer_host/render_frame_host_impl.cc
// Upstream: content/browser/renderer_host/navigation_request.cc

#ifndef MITTO_DOM_CREATE_WINDOW_H_
#define MITTO_DOM_CREATE_WINDOW_H_

#include <string_view>

#include "mitto/dom/frame_navigation.h"
#include "url/gurl.h"

namespace mitto {

class Frame;
class Window;
struct FrameLoadRequest;

// WebWindowFeatures: what of window.open()'s features a Page keeps. Its size
// and place, which Blink keeps too, are the Machine's window's in every
// window, a Known Gap.
struct WindowFeatures {
  // Whether the window is a popup rather than a tab, whose bars are not
  // visible to its pages.
  bool is_popup = false;
  bool noopener = false;
  bool noreferrer = false;
  bool background = false;
  bool persistent = false;
};

// GetWindowFeaturesFromString(): `features` read as Blink reads them, a list
// of keys, each with a value or none, that white space, '=' and ',' part.
WindowFeatures GetWindowFeaturesFromString(std::u16string_view features);

// CreateNewWindow(): the top-level frame of a new window that `opener_frame`'s
// document opens for a navigation to `url`, named `name`, or "" for _blank,
// as `features` ask, or null. None opens while a document of the opener's
// page dispatches the events of a page that is left, for a javascript: URL
// that the opener's policies refuse, for a URL that the opener may not
// display, or in a sandbox without allow-popups, which the console says. Once
// the Page has asked for one, Chrome's pop-up blocker may refuse it, which
// `opener_frame` hears of unless it is to be of `container_type` kBackground.
// The new window takes the opener's sandbox, unless allow-popups-to-escape-
// sandbox lets it go.
Frame* CreateNewWindow(Frame& opener_frame,
                       const GURL& url,
                       std::u16string_view name,
                       const WindowFeatures& features,
                       WindowContainerType container_type);

// WebContentsImpl::CreateNewWindow(): what Chrome's browser does at once with
// a new window that has no opener, which the opener's renderer cannot reach:
// it loads `request` in `window`, the window's top-level one, but about:blank
// for a javascript: URL, which RenderFrameImpl::CreateNewWindow() sends the
// browser as about:blank, with no body.
void LoadWindowWithNoOpener(Window& window, const FrameLoadRequest& request);

// RenderFrameImpl::OpenURL() and Browser::OpenURLFromTab(): opens the tab or
// the window that `request`'s policy asks for, with no opener, and loads
// `request` there, if the pop-up blocker lets the frame of `window` open one.
void OpenUrl(Window& window, const FrameLoadRequest& request);

// Whether the Cross-Origin-Opener-Policy of `window`'s policy container is
// "same-origin", with COEP or not (Document::CoopSuppressesOpeners()): its
// top-level document's where it is of that document's origin, as Chrome's
// browser gives a frame's document as it commits (NavigationRequest), and the
// default otherwise. A document that inherits the policy container takes it:
// the initial about:blank of a window that `window` opens, and a top-level
// blob: URL's document whose navigation it starts.
bool PolicyContainerCoopSuppressesOpeners(const Window& window);

}  // namespace mitto

#endif  // MITTO_DOM_CREATE_WINDOW_H_
