// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What Chrome's favicon driver fetches of the top-level document: the icons
// that Blink's Document::IconURLs() gives, which LocalFrame::UpdateFaviconURL()
// sends the browser once the document's load event is done, and again each
// time an icon link changes and at the end of a navigation within the
// document. The browser's FaviconHandler starts over from the best candidate
// for each list that differs from the one before, and downloads it through
// the renderer's ImageDownloader, as a request of the kind favicon, and the
// next if no image comes of it. The favicon service keeps what it fetched, so
// the Page fetches an icon URL once.
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/icon_url.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/platform/exported/web_icon_sizes_parser.cc
// Upstream: components/favicon/core/favicon_handler.cc
// Upstream: components/favicon/content/content_favicon_driver.cc

#ifndef MITTO_PAGE_FAVICON_LOADER_H_
#define MITTO_PAGE_FAVICON_LOADER_H_

namespace mitto {

class Document;

// LocalFrame::UpdateFaviconURL() of the top-level frame's `document`, which
// has dispatched its load event, and what the browser's FaviconHandler does
// with its icons: a list that differs from the last one drops what the search
// before it would still bring, and the first favicon candidate that the Page
// has not fetched yet goes, from a later task, as the favicon service answers
// from another thread, as a request of the kind favicon, and the next if no
// image comes of it. A data: icon fetches nothing.
void UpdateFaviconURL(Document& document);

// FrameLoader::DidFinishNavigation() as the top-level `document`'s load
// completes: ProgressTracker::ProgressCompleted() tells the browser of its
// icons, as UpdateFaviconURL() does, unless an intercepted navigation is
// ongoing, which holds the frame's progress until it finishes.
void DidFinishLoad(Document& document);

// FaviconHandler::FetchFavicon() for a navigation of the top-level frame to
// `document`, a new one or one that the back/forward cache kept: the search
// starts over, and drops what the one before would still bring, as the next
// list counts as new.
void DidCommitNavigation(Document& document);

// The same for a navigation within the top-level frame's `document` to
// another URL.
void DidNavigateWithinDocument(Document& document);

}  // namespace mitto

#endif  // MITTO_PAGE_FAVICON_LOADER_H_
