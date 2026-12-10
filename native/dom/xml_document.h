// Copyright (C) 2014 Samsung Electronics. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//  * Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
//  * Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The DOM's XMLDocument, the interface of the documents that
// DOMImplementation's createDocument() makes. It adds nothing to Document;
// its MIME type follows the namespace of the element it was made for.
//
// Upstream: third_party/blink/renderer/core/dom/xml_document.h
// Upstream: third_party/blink/renderer/core/dom/xml_document.cc

#ifndef MITTO_DOM_XML_DOCUMENT_H_
#define MITTO_DOM_XML_DOCUMENT_H_

#include <string>

#include "mitto/dom/document.h"

namespace mitto {

class XMLDocument final : public Document {
 public:
  // An XML document whose contentType is `content_type`, such as
  // "application/xhtml+xml", as Blink's XMLDocument::CreateXHTML() makes one,
  // or "image/svg+xml", as CreateSVG() does.
  static XMLDocument* Create(std::u16string content_type);

  explicit XMLDocument(std::u16string content_type);
  ~XMLDocument() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

 protected:
  // Document's: a copy is an XMLDocument too.
  Document* CloneDocumentWithoutChildren() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_XML_DOCUMENT_H_
