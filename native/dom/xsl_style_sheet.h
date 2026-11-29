/*
 * This file is part of the XSL implementation.
 *
 * Copyright (C) 2004, 2006, 2008, 2012 Apple Inc. All rights reserved.
 * Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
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

// An XSLT style sheet as Blink's XSLStyleSheet holds one for XSLTProcessor:
// the markup of the node that importStylesheet() was given, parsed by libxml2
// into a tree, which libxslt compiles for one transform and then owns.
//
// It is not a StyleSheet that a page sees: XSLTProcessor never gives it out.
// A sheet's xsl:import and xsl:include load nothing yet, so a sheet that has
// one does not compile, as one of a document of no frame does not (a Known
// Gap, docs/runtime.md).
//
// Upstream: third_party/blink/renderer/core/xml/xsl_style_sheet.h
// Upstream: third_party/blink/renderer/core/xml/xsl_style_sheet_libxslt.cc

#ifndef MITTO_DOM_XSL_STYLE_SHEET_H_
#define MITTO_DOM_XSL_STYLE_SHEET_H_

#include <libxml/tree.h>
#include <libxslt/xsltInternals.h>

#include <string>

#include "base/memory/raw_ptr.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class Document;
class Node;

class XSLStyleSheet final : public cppgc::GarbageCollected<XSLStyleSheet> {
 public:
  // A sheet of `root`, which XSLTProcessor imports, whose errors go to the
  // console of `owner_document`'s frame, at `url`, the URL of `root`'s
  // document.
  XSLStyleSheet(Document* owner_document, Node* root, GURL url);
  XSLStyleSheet(const XSLStyleSheet&) = delete;
  XSLStyleSheet& operator=(const XSLStyleSheet&) = delete;
  ~XSLStyleSheet();

  void Trace(cppgc::Visitor* visitor) const;

  // Parses `source` whole into the sheet's tree, with the errors of the parse
  // going to the console of its owner document's frame, if it has one.
  // Returns whether there is a tree.
  bool ParseString(const std::u16string& source);

  // The document whose frame's console takes the sheet's errors.
  Document* OwnerDocument() const;

  // The tree, or null if there is none or libxslt has it.
  xmlDocPtr GetDocument() const { return stylesheet_doc_; }
  // Compiles the tree, which libxslt then owns, or returns null if it does not
  // compile. A tree that failed once is never compiled again, since libxslt
  // may have spoiled it.
  xsltStylesheetPtr CompileStyleSheet();
  // Forgets the tree, which a compiled sheet holds now.
  void ClearDocuments();

 private:
  const cppgc::Member<Node> owner_node_;
  const GURL final_url_;
  raw_ptr<xmlDoc> stylesheet_doc_ = nullptr;
  bool stylesheet_doc_taken_ = false;
  bool compilation_failed_ = false;
  const cppgc::Member<Document> owner_document_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XSL_STYLE_SHEET_H_
