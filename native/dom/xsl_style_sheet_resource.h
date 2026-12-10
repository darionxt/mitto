// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2000 Peter Kelly (pmk@post.com)
// Copyright (C) 2005, 2006, 2008, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Copyright (C) 2011 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

// What XSLT loads synchronously, as Blink's XSLStyleSheetResource and
// RawResource fetch it while the renderer waits: a request through the
// Session, in mode same-origin, whose response the Page's main thread waits
// for, running nothing else, as Chrome's renderer waits for its synchronous
// loads. A document of no window, such as DOMParser's, loads nothing, as
// Blink's documents of no frame fetch nothing, and a URL of another origin is
// refused before anything is asked, with Blink's console error.
//
// Upstream: third_party/blink/renderer/core/loader/resource/xsl_style_sheet_resource.cc
// Upstream: third_party/blink/renderer/core/loader/base_fetch_context.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/raw_resource.cc
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser.cc
// Upstream: third_party/blink/renderer/platform/loader/allowed_by_nosniff.cc

#ifndef MITTO_DOM_XSL_STYLE_SHEET_RESOURCE_H_
#define MITTO_DOM_XSL_STYLE_SHEET_RESOURCE_H_

#include <optional>
#include <string>
#include <string_view>

#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

class Document;
class ExecutionContext;
class Window;
struct FetchResponseHead;

// A style sheet that a synchronous load gave: its text, decoded as XML is,
// and the URL its response came from, after any redirects.
struct LoadedXslStyleSheet {
  std::u16string text;
  GURL url;
};

// The window of `document`'s execution context: its window while it is its
// window's document, its creator's for a document of no window, such as
// DOMParser's, and none for one that has left its window.
Window* ExecutionContextWindowOf(const Document& document);

// KURL(base, relative): `relative` resolved against `base`, or as it is where
// `base` is no URL.
GURL ResolveAgainst(const GURL& base, std::string_view relative);
// BaseFetchContext::CanRequest() for mode same-origin: a URL of another origin
// than `context`'s is refused, with the console error of
// PrintAccessDeniedMessage(), which names the URL of a window's document or of
// a worker. A data: URL would be allowed, but the Session takes none.
bool CanRequestInModeSameOrigin(ExecutionContext& context, const GURL& url);

// SecurityOrigin::Create() of a URL that a request names: a blob:null URL's
// is the origin of the context that made it, while it is registered, as
// BlobURLNullOriginMap keeps it.
url::Origin RequestUrlOrigin(const GURL& url);
// XSLStyleSheetResource's text: `body`, decoded as XML content is, with the
// charset of `head`'s Content-Type over what the content declares.
std::u16string DecodeXslStyleSheet(const FetchResponseHead& head,
                                   const std::string& body);

// XSLStyleSheetResource::FetchSynchronously(): `url` asked for as a style sheet
// of XSLT, the Request Kind xslt, for `document`, whose window's fetcher asks,
// with the resource timing's initiator type "xml". Nothing for a response of
// a status of 400 or more, as for any resource that is not raw, and for a
// request that fails.
std::optional<LoadedXslStyleSheet> FetchXslStyleSheetSynchronously(
    Document& document,
    const GURL& url);

// RawResource::FetchSynchronously(), as XSLT's document() asks: `url` in mode
// same-origin with credentials, of destination empty, for `document`, the
// source's, whose window's fetcher asks, with the initiator type "xml". The
// body whatever the response's status, as a raw resource takes it, and
// nothing for a request that fails or a body that is empty.
std::optional<std::string> FetchRawSynchronously(Document& document,
                                                 const GURL& url);

// OpenFunc() of Blink's XMLDocumentParser: an external entity or DTD that
// libxml2 asks for in an XSLT parse of `document`'s, the current document of
// its XmlDocumentParserScope, fetched as FetchRawSynchronously() fetches. None
// for the DTDs of XHTML and SVG, which are never asked for, for a URL of
// another origin, with the console error, for a request that fails, and for a
// response that says X-Content-Type-Options: nosniff and is not an external
// entity's type, with Blink's console error. A document of no window fetches
// nothing, but its creator's window says that it refuses another origin.
std::optional<std::string> FetchXmlExternalResourceSynchronously(
    Document& document,
    const GURL& url);

}  // namespace mitto

#endif  // MITTO_DOM_XSL_STYLE_SHEET_RESOURCE_H_
