/*
 * Copyright (C) 2009 Apple Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

// libxml2's error functions, which belong to the thread, set for one parse or
// transform and put back after it, as Blink's XMLDocumentParserScope sets them,
// with the document whose window asks for what libxml2 loads meanwhile: the
// external entities and DTDs of XSLT's parses. A function that is null stays as
// it was, and a null document loads nothing.
//
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser_scope.h
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser_scope.cc

#ifndef MITTO_DOM_XML_DOCUMENT_PARSER_SCOPE_H_
#define MITTO_DOM_XML_DOCUMENT_PARSER_SCOPE_H_

#include <libxml/xmlerror.h>

#include "base/memory/raw_ptr.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Document;

class XmlDocumentParserScope {
  CPPGC_STACK_ALLOCATED();

 public:
  XmlDocumentParserScope(Document* document,
                         xmlGenericErrorFunc generic_error_func,
                         xmlStructuredErrorFunc structured_error_func,
                         void* error_context);
  XmlDocumentParserScope(const XmlDocumentParserScope&) = delete;
  XmlDocumentParserScope& operator=(const XmlDocumentParserScope&) = delete;
  ~XmlDocumentParserScope();

  // The document of the innermost scope, or null outside every scope.
  static Document* CurrentDocument();

 private:
  Document* const old_document_;
  const xmlGenericErrorFunc old_generic_error_func_;
  const xmlStructuredErrorFunc old_structured_error_func_;
  const raw_ptr<void> old_generic_error_context_;
  const raw_ptr<void> old_structured_error_context_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XML_DOCUMENT_PARSER_SCOPE_H_
