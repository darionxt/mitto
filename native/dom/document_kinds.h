// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2010 Apple Inc. All rights reserved.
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
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2008 Apple Inc. All Rights Reserved.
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
// The trees that Blink's documents of a JSON, an image and a media response
// build in place of parsing markup, as a top-level frame of Windows Chrome
// shows them: JSON's text in a pre, an image in an img, and audio or video in
// a video element, with Blink's attributes and inline styles. An image's
// size comes from its header, which titles its document, but no image is
// decoded nor any media played, so what of the img's style follows its size
// or whether it moves is a Known Gap.
//
// Upstream: third_party/blink/renderer/core/html/json_document.cc
// Upstream: third_party/blink/renderer/core/html/image_document.cc
// Upstream: third_party/blink/renderer/core/html/media/media_document.cc

#ifndef MITTO_DOM_DOCUMENT_KINDS_H_
#define MITTO_DOM_DOCUMENT_KINDS_H_

namespace mitto {

class Document;
class Element;
class Resource;

// JSONDocumentParser::CreateDocumentStructure(): html, a head with metas of
// the color scheme and the charset, and a body with the pre that holds the
// text and the container of the formatter's control, whose user agent shadow
// root a page cannot reach. Returns the pre.
Element& BuildJsonDocument(Document& document);

// ImageDocument::CreateDocumentStructure() for the outermost frame, which
// shrinks the image to fit: html, a head with the viewport's meta, and a body
// with the img of the document's URL, with their inline styles, whose image
// is `content`, the document's own response, which fetches nothing.
void BuildImageDocument(Document& document, Resource& content);
// ImageDocumentParser::Finish() once `content` has all of the body:
// UpdateTitle(), the file's name and the image's size, as its header gives
// it, and ImageLoaded(), the img's style of an image that has loaded and does
// not move, as Chrome gives it whether or not the image decodes. An animated
// image's, which has no transition, is the Known Gap.
void ImageDocumentLoaded(Document& document, const Resource& content);

// MediaDocumentParser::CreateDocumentStructure(): html, a head with the
// viewport's meta, and a body with a video element that plays the document's
// URL, of the document's MIME type, for audio too.
void BuildMediaDocument(Document& document);

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_KINDS_H_
