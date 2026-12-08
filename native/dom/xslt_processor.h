/*
 * This file is part of the XSL implementation.
 *
 * Copyright (C) 2004, 2007, 2008 Apple, Inc. All rights reserved.
 * Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple, Inc. All rights reserved.
 * Copyright (C) 2005, 2006 Alexey Proskuryakov <ap@webkit.org>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

/*
 * Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
 * reserved.
 * Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
 * Copyright (C) 2011 Igalia S.L.
 * Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

// XSLTProcessor, as Blink runs it on libxslt: importStylesheet() keeps a node,
// whose markup each transform parses and compiles again; transformToDocument()
// makes a document of no window, whose scripts never run, and
// transformToFragment() a fragment of the output document, whose HTML scripts
// run once they are connected. Parameters are strings keyed by their local
// name alone. Every failure gives null, and the errors of the style sheet's
// parse go to the console of its owner document's frame.
//
// libxslt is set up as Blink sets it: writes forbidden, EXSLT's node-set(),
// xsl:sort by ICU's collation, twice libxslt's limit of variables, and a
// result written as UTF-8 without an XML declaration, whatever xsl:output
// says.
//
// A transform loads nothing yet: xsl:import, xsl:include and document() of a
// URL fail, as they do from a document of no frame (a Known Gap,
// docs/runtime.md). Nor does the Page report the deprecation to a
// ReportingObserver or to DevTools, which it lacks.
//
// Upstream: third_party/blink/renderer/core/xml/xslt_processor.h
// Upstream: third_party/blink/renderer/core/xml/xslt_processor.cc
// Upstream: third_party/blink/renderer/core/xml/xslt_processor_libxslt.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.cc

#ifndef MITTO_DOM_XSLT_PROCESSOR_H_
#define MITTO_DOM_XSLT_PROCESSOR_H_

#include <libxml/tree.h>
#include <libxml/xmlerror.h>
#include <libxslt/xsltInternals.h>

#include <map>
#include <optional>
#include <string>

#include "base/compiler_specific.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;
class DocumentFragment;
class Node;
class Window;
class XSLStyleSheet;

// The heart of a transform, on trees of libxml2's own, which the fuzz target
// xslt_fuzzer drives too: `sheet`, compiled, applied to `source` with
// `parameters`, as Blink's TransformToString() applies it once it has both,
// and the result written as text. `mime_type` comes in as the method for a
// sheet that names none, "text/html" for HTML, and goes out as the result's,
// with the encoding that xsl:output names, if any. Returns false on any
// failure. The caller sets libxslt's loader and frees both trees.
bool ApplyXslt(xsltStylesheetPtr sheet,
               xmlDocPtr source,
               const std::map<std::u16string, std::u16string>& parameters,
               std::u16string& mime_type,
               std::u16string& result,
               std::optional<std::u16string>& encoding);

// A text result as a well-formed XHTML document with the text in a <pre>, as
// Blink makes a document of one.
std::u16string TextAsXhtmlDocument(std::u16string text);

// SourceHasPolyfillScript(): whether `source_document`'s transform source has
// an XHTML script with src among its root element's children or theirs, which
// never runs where XSLT does, as the parser stops before it, and so says that
// the site has prepared for XSLT's removal.
bool SourceHasPolyfillScript(Document& source_document);
// InjectXSLTWarningBanner(): Chrome 157's banner of XSLT's deprecation, first
// in the body of `document`, a transform's result that its frame has
// committed, or in its document's element, with a CAP alert's own text when
// the source is one, unless the source prepared for the removal or the
// result's window has a polyfill's createXSLTTransformModule.
void InjectXsltWarningBanner(Document& document,
                             bool source_is_cap_alert,
                             bool source_has_polyfill_script);

class XSLTProcessor final : public bindings::ScriptWrappable {
 public:
  // A processor of the current window's document, which Blink's
  // CallWith=Document gives, with Chrome's warning of the deprecation in the
  // window's console, once for its page.
  static XSLTProcessor* Create(bindings::ExceptionState& exception_state);
  // A processor of `document`'s, as Blink makes one for the transform that its
  // xml-stylesheet processing instruction asks for, with the same warning in
  // its window's console.
  static XSLTProcessor* CreateForProcessingInstruction(Document& document);

  explicit XSLTProcessor(Document& document);
  ~XSLTProcessor() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void ImportStylesheet(Node* style) { stylesheet_root_node_ = style; }
  DocumentFragment* TransformToFragment(Node* source, Document* output);
  Document* TransformToDocument(Node* source);
  void SetParameter(const std::optional<std::u16string>& namespace_uri,
                    const std::u16string& local_name,
                    const std::u16string& value);
  std::optional<std::u16string> GetParameter(
      const std::optional<std::u16string>& namespace_uri,
      const std::u16string& local_name) const;
  void RemoveParameter(const std::optional<std::u16string>& namespace_uri,
                       const std::u16string& local_name);
  void ClearParameters() { parameters_.clear(); }
  void Reset();

  // SetXSLStyleSheet(): the sheet that a processing instruction loaded, which
  // the next transform compiles.
  void SetXSLStyleSheet(XSLStyleSheet* sheet) { stylesheet_ = sheet; }
  // Transforms `source`, as Blink's TransformToString(): the result's text, its
  // MIME type, "text/html", "text/plain" or "application/xml", and the
  // encoding that xsl:output names, if any. `mime_type` comes in as the method
  // to take when the sheet names none: "text/html" for HTML. A document that
  // its parser left a transform source is that tree, and any other source its
  // markup parsed again, whose root element, if it is a CAP alert, makes the
  // source's document one. Returns false on any failure.
  bool TransformToString(Node& source,
                         std::u16string& mime_type,
                         std::u16string& result,
                         std::optional<std::u16string>& encoding);

  // libxml2's error functions for a style sheet's parse: the generic one,
  // which drops what it gets, and the structured one, which puts each error in
  // the console of `user_data`, a Window or null, as ConsoleOf() gives it.
  PRINTF_FORMAT(2, 3)
  static void GenericErrorFunc(void* user_data, const char* message, ...);
  static void ParseErrorFunc(void* user_data, const xmlError* error);
  // The window whose console takes the errors of a parse for `document`: its
  // window while it is its frame's, as Blink's FrameConsole is, else null.
  static Window* ConsoleOf(Document* document);

 private:
  // A document of no window made from a transform's result, as Blink's
  // CreateDocumentFromSource() makes one with no frame.
  Document* CreateDocumentFromSource(
      std::u16string source,
      const std::optional<std::u16string>& encoding,
      const std::u16string& mime_type,
      Node& source_node);

  cppgc::Member<XSLStyleSheet> stylesheet_;
  cppgc::Member<Node> stylesheet_root_node_;
  const cppgc::Member<Document> document_;
  std::map<std::u16string, std::u16string> parameters_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XSLT_PROCESSOR_H_
