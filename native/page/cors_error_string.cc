// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/cors_error_string.h"

#include "base/strings/strcat.h"

namespace mitto {
namespace {

std::string_view ShortAddressSpace(network::IPAddressSpace space) {
  switch (space) {
    case network::IPAddressSpace::kUnknown:
      return "unknown";
    case network::IPAddressSpace::kPublic:
      return "public";
    case network::IPAddressSpace::kLocal:
      return "local";
    case network::IPAddressSpace::kLoopback:
      return "loopback";
  }
}

}  // namespace

std::string_view ResourceTypeToString(const PageRequest& request,
                                      std::u16string_view initiator_type) {
  // A loader that names no initiator has the type "other" in the Performance
  // Timeline, and a RawResource of it is a plain resource here. A stale
  // revalidation, the one GET that takes no stale response, is such a one,
  // whatever it revalidates.
  const bool unnamed = initiator_type == u"other";
  if (unnamed && request.method == "GET" && !request.allows_stale) {
    return "resource";
  }
  switch (request.kind) {
    case PageRequestKind::kScript:
      // importScripts() loads a RawResource too.
      return unnamed ? "resource" : "script";
    case PageRequestKind::kModule:
    case PageRequestKind::kModuleJson:
    case PageRequestKind::kModuleCss:
    case PageRequestKind::kPaintWorklet:
    // A module of a module worker's top-level graph. The worker's own script
    // is the browser's to load, which writes nothing.
    case PageRequestKind::kWorker:
      return "script";
    case PageRequestKind::kImage:
      // Of an image's requests, only that of the document that an SVG use
      // element names is in mode same-origin.
      return request.mode == PageRequestMode::kSameOrigin ? "SVG document"
                                                          : "image";
    case PageRequestKind::kObjectImage:
    case PageRequestKind::kEmbedImage:
      return "image";
    case PageRequestKind::kStyle:
      return "CSS stylesheet";
    case PageRequestKind::kFont:
      return "font";
    case PageRequestKind::kPrefetch:
      return "link prefetch resource";
    case PageRequestKind::kXslt:
      return "XSL stylesheet";
    case PageRequestKind::kTrack:
      return "text track";
    // InitiatorTypeNameToString(), of RawResources.
    case PageRequestKind::kXhr:
      return "XMLHttpRequest";
    case PageRequestKind::kFetch:
      if (request.link_preload) {
        return "link element resource";
      }
      // What XSLT's document() loads.
      if (initiator_type == u"xml") {
        return "XML resource";
      }
      return initiator_type == u"fetch" ? "fetch" : "resource";
    case PageRequestKind::kBeacon:
    case PageRequestKind::kPing:
    case PageRequestKind::kEventSource:
    case PageRequestKind::kFavicon:
    // Navigations, which the browser loads.
    case PageRequestKind::kNavigation:
    case PageRequestKind::kIframe:
    case PageRequestKind::kFrame:
    case PageRequestKind::kObject:
    case PageRequestKind::kEmbed:
      return "resource";
  }
}

std::string GetErrorStringForConsoleMessage(
    const network::CorsErrorStatus& status,
    const GURL& initial_request_url,
    const GURL& last_request_url,
    const url::Origin& origin,
    std::string_view resource_type) {
  std::string message = base::StrCat(
      {"Access to ", resource_type, " at '", last_request_url.spec(), "' "});
  if (initial_request_url != last_request_url) {
    base::StrAppend(&message,
                    {"(redirected from '", initial_request_url.spec(), "') "});
  }
  base::StrAppend(&message, {"from origin '", origin.Serialize(),
                             "' has been blocked by CORS policy: "});
  switch (status.cors_error) {
    case network::CorsError::kInsecureLocalNetwork:
      base::StrAppend(&message,
                      {"The request client is not a secure context and the "
                       "resource is in more-private address space `",
                       ShortAddressSpace(status.resource_address_space), "`."});
      break;
    case network::CorsError::kInvalidLocalNetworkAccess:
      base::StrAppend(&message,
                      {"Request had a target IP address space of `",
                       ShortAddressSpace(status.inconsistent_address_space),
                       "` yet the resource is in address space `",
                       ShortAddressSpace(status.resource_address_space), "`."});
      break;
    case network::CorsError::kLocalNetworkAccessPermissionDenied:
      base::StrAppend(&message,
                      {"Permission was denied for this request to access the `",
                       ShortAddressSpace(status.resource_address_space),
                       "` address space."});
      break;
  }
  return message;
}

}  // namespace mitto
