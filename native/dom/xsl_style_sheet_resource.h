/*
    Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
    Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
    Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
    Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
    Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Library General Public
    License as published by the Free Software Foundation; either
    version 2 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Library General Public License for more details.

    You should have received a copy of the GNU Library General Public License
    along with this library; see the file COPYING.LIB.  If not, write to
    the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
    Boston, MA 02110-1301, USA.
*/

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

#ifndef MITTO_DOM_XSL_STYLE_SHEET_RESOURCE_H_
#define MITTO_DOM_XSL_STYLE_SHEET_RESOURCE_H_

#include <optional>
#include <string>

#include "url/gurl.h"

namespace mitto {

class Document;

// A style sheet that a synchronous load gave: its text, decoded as XML is,
// and the URL its response came from, after any redirects.
struct LoadedXslStyleSheet {
  std::u16string text;
  GURL url;
};

// XSLStyleSheetResource::FetchSynchronously(): `url` asked for as a style sheet
// of XSLT, the Request Kind xslt, for `document`, whose window's fetcher asks,
// with the resource timing's initiator type "xml". Nothing for a response of
// a status of 400 or more, as for any resource that is not raw, and for a
// request that fails.
std::optional<LoadedXslStyleSheet> FetchXslStyleSheetSynchronously(
    Document& document,
    const GURL& url);

}  // namespace mitto

#endif  // MITTO_DOM_XSL_STYLE_SHEET_RESOURCE_H_
