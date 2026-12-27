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
// Copyright (C) 2006 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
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
// Upstream: third_party/blink/renderer/core/svg/svg_resource_document_content.cc
// Upstream: third_party/blink/renderer/core/svg/graphics/isolated_svg_document_host.cc

#include "mitto/dom/svg_resource_document.h"

#include <string>

#include "base/containers/span.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/xml_document.h"
#include "mitto/encoding/text_resource_decoder.h"

namespace mitto {

Document& ParseSvgResourceDocument(std::string_view body,
                                   const GURL& url,
                                   Document& user) {
  // LocalFrame::ForceSynchronousDocumentInstall(): UTF-8, whatever charset the
  // response has, unless a byte order mark says otherwise.
  TextResourceDecoder decoder(TextResourceDecoderOptions(
      TextResourceDecoderOptions::ContentType::kXml, "UTF-8"));
  decoder.SetEncoding(
      "UTF-8", TextResourceDecoder::EncodingSource::kEncodingFromHttpHeader);
  std::u16string text = decoder.Decode(base::as_byte_span(body));
  text += decoder.Flush();

  XMLDocument* const document = XMLDocument::Create(u"image/svg+xml");
  // None, though a script may run now, so its policies hold nothing, no handler
  // comes of an attribute, and no import has a fetcher.
  document->SetCreator(nullptr);
  document->SetUrl(base::UTF8ToUTF16(url.spec()));
  document->SetIsSvgResourceOf(user);
  document->SetContent(text);
  return *document;
}

}  // namespace mitto
