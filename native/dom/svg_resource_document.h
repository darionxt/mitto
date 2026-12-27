// Copyright (C) 2010 Rob Buis <rwlbuis@gmail.com>
// Copyright (C) 2011 Cosmin Truta <ctruta@gmail.com>
// Copyright (C) 2012 University of Szeged
// Copyright (C) 2012 Renata Hodovan <reni@webkit.org>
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
// The documents of the SVG files that <use> elements name an element of. One
// has no window, so it runs no script and loads nothing, neither an import of
// its sheets nor an image, but its own style rules reach the copies of its
// elements.
//
// Upstream: third_party/blink/renderer/core/svg/svg_resource_document_content.h
// Upstream: third_party/blink/renderer/core/svg/svg_resource_document_content.cc

#ifndef MITTO_DOM_SVG_RESOURCE_DOCUMENT_H_
#define MITTO_DOM_SVG_RESOURCE_DOCUMENT_H_

#include <string_view>

#include "url/gurl.h"

namespace mitto {

class Document;

// SVGResourceDocumentContent::UpdateDocument(): the document of `body`, which
// came from `url`, for the copies of its elements in `user`.
Document& ParseSvgResourceDocument(std::string_view body,
                                   const GURL& url,
                                   Document& user);

}  // namespace mitto

#endif  // MITTO_DOM_SVG_RESOURCE_DOCUMENT_H_
