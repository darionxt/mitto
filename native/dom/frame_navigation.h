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
//
// Which frame a link or window.open() names as its target, and whether a
// frame's document may navigate it, as Blink's FrameTree and LocalFrame have
// it.
//
// Upstream: third_party/blink/renderer/core/page/frame_tree.cc
// Upstream: third_party/blink/renderer/core/page/create_window.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/core/frame/local_dom_window.cc
// Upstream: third_party/blink/renderer/core/page/chrome_client.cc
// Upstream: third_party/blink/renderer/core/page/chrome_client_impl.cc
// Upstream: chrome/browser/chrome_content_browser_client.cc

#ifndef MITTO_DOM_FRAME_NAVIGATION_H_
#define MITTO_DOM_FRAME_NAVIGATION_H_

#include <string>
#include <string_view>

#include "base/memory/raw_ptr_exclusion.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

class Element;
class Frame;
class Window;

// LocalFrame::CanNavigate(): whether the document of `source` may navigate
// `target` to `url`, and if not, its console says why. A Page has no user
// activation, so nothing that takes one may.
bool CanNavigate(Frame& source, Frame& target, const GURL& url);

// SecurityOrigin::CanDisplay() and SchemeRegistry::IsDirectLaunchScheme():
// whether the document of `window` may show `url`, and if not, its console says
// why: no file: URL, no blob: or filesystem: URL of another origin, none of
// Chrome's own schemes, and none that starts Chrome.
bool CanDisplay(Window& window, const GURL& url);
// The same of a subresource of a fetch client of `origin`, which says
// nothing: a direct-launch scheme holds navigations alone.
bool CanDisplaySubresource(const url::Origin& origin, const GURL& url);

// The script of the javascript: URL `url`: its text after the scheme, its
// escapes decoded as UTF-8, or as Latin-1 where they are not UTF-8.
std::u16string JavascriptUrlSource(const GURL& url);

// LocalDOMWindow::AllowInlineJavascriptUrl(): whether the policies of `window`
// let a javascript: URL whose script is `source` run, which they check as the
// whole URL, its escapes decoded, at line 1 of the window's URL. A refusal is
// reported at `element`, the element of the frame that it would navigate, if
// any.
bool AllowInlineJavascriptUrl(Window& window,
                              std::u16string_view source,
                              Element* element);

// mojom::WindowContainerType: what window.open()'s features ask of a new
// window, which a link or a form never asks: a background window, a
// persistent one, or a normal one.
enum class WindowContainerType { kNormal, kBackground, kPersistent };

struct WindowFeatures;

// FrameTree::FindOrCreateFrameForNavigation() of a link or a form: the frame
// that `name` names for a navigation of `source` to `url`, in its tree or in
// another window of its browsing context group, or null for one that it may
// not navigate, and for a new window, which MayOpenWindow() withholds, or
// Chrome's pop-up blocker refuses, which `source` hears of unless the window
// is to be of `container_type` kBackground. A link or a form opens no window
// yet, a Known Gap.
Frame* FindFrameForNavigation(Frame& source,
                              std::u16string_view name,
                              const GURL& url,
                              WindowContainerType container_type);

// FrameTree::FindOrCreateFrameForNavigation() of window.open(): the frame that
// `name` names, as FindFrameForNavigation() finds it, or a new window's
// top-level frame, which CreateNewWindow() opens as `features` ask, and
// whether it is one.
struct FrameForNavigation {
  // A frame of the Page, which outlives the call that this is the result of,
  // as Blink's FrameTree::FindResult is stack allocated.
  RAW_PTR_EXCLUSION Frame* frame = nullptr;
  bool new_window = false;
};
FrameForNavigation FindOrCreateFrameForNavigation(
    Frame& source,
    std::u16string_view name,
    const GURL& url,
    const WindowFeatures& features,
    WindowContainerType container_type);

// The checks of CreateNewWindow() and ChromeClientImpl::CreateWindow() before
// a new window that `opener_frame`'s document asks for to navigate to `url`:
// none while a document of the opener's page dispatches the events of a page
// that is left, none for a javascript: URL that the opener's policies refuse
// or a URL that it may not display, and none in a sandbox without
// allow-popups, which the console says.
bool MayOpenWindow(Frame& opener_frame, const GURL& url);

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_NAVIGATION_H_
