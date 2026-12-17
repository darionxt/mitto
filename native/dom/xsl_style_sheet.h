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
// Its parse loads each xsl:import and then each xsl:include synchronously, as
// a child sheet, from its owner document's window (xsl_style_sheet_resource.h),
// which libxslt is handed as it compiles the sheet.
//
// Upstream: third_party/blink/renderer/core/xml/xsl_style_sheet.h
// Upstream: third_party/blink/renderer/core/xml/xsl_style_sheet_libxslt.cc

#ifndef MITTO_DOM_XSL_STYLE_SHEET_H_
#define MITTO_DOM_XSL_STYLE_SHEET_H_

#include <libxml/tree.h>
#include <libxslt/xsltInternals.h>

#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/style_sheet.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class Document;
class Node;

class XSLStyleSheet final : public StyleSheet {
 public:
  // A sheet of `root`, which XSLTProcessor imports, whose errors go to the
  // console of `owner_document`'s frame, at `final_url`, the URL of `root`'s
  // document, or one that `root`, a processing instruction, names as
  // `original_url`, whose response came from `final_url`. An `embedded` one is
  // an element of `root`'s document, whose ID `root`, its processing
  // instruction, names.
  XSLStyleSheet(Document* owner_document,
                Node* root,
                std::string original_url,
                GURL final_url,
                bool embedded = false);
  // A sheet that `parent` imports or includes from `href`, as its
  // `original_url`, whose response came from `final_url`.
  XSLStyleSheet(XSLStyleSheet* parent,
                std::string original_url,
                GURL final_url);
  XSLStyleSheet(const XSLStyleSheet&) = delete;
  XSLStyleSheet& operator=(const XSLStyleSheet&) = delete;
  ~XSLStyleSheet() override;

  // A page sees it as a plain StyleSheet.
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // StyleSheet:
  std::u16string Type() const override;
  std::optional<std::u16string> Href() const override;
  Node* OwnerNode() const override;
  XSLStyleSheet* ParentStyleSheet() const override;
  std::optional<std::u16string> Title() const override;
  MediaList* Media() override;
  bool Disabled() const override;
  void SetDisabled(bool disabled) override;

  // The node that had it has let go of it.
  void ClearOwnerNode() { owner_node_ = nullptr; }

  // Parses `source` whole into the sheet's tree, with the errors of the parse
  // going to the console of its owner document's frame, if it has one, then
  // loads its imports and includes. Returns whether there is a tree.
  bool ParseString(const std::u16string& source);

  // The document whose frame's console takes the sheet's errors and whose
  // window loads its children: the first of it and the sheets above it that
  // has one, or that has a node.
  Document* OwnerDocument() const;
  const GURL& BaseUrl() const { return final_url_; }
  const std::string& href() const { return original_url_; }

  // The tree of the child sheet whose href, resolved against `parent_doc`'s
  // base, is `uri`, for libxslt as it compiles an import or include of
  // `parent_doc`, which then owns it. Null if there is none.
  xmlDocPtr LocateStylesheetSubResource(xmlDocPtr parent_doc,
                                        const xmlChar* uri);

  // The tree, or null if there is none or libxslt has it. An embedded one's
  // is its document's, from which the document is transformed.
  xmlDocPtr GetDocument() const;
  // Compiles the tree, which libxslt then owns, or returns null if it does not
  // compile. A tree that failed once is never compiled again, since libxslt
  // may have spoiled it.
  xsltStylesheetPtr CompileStyleSheet();
  // Forgets the trees of it and its children, which a compiled sheet holds
  // now.
  void ClearDocuments();

 private:
  void LoadChildSheets();
  void LoadChildSheet(const std::string& href);
  void MarkAsProcessed();

  cppgc::Member<Node> owner_node_;
  bool disabled_ = false;
  const std::string original_url_;
  const GURL final_url_;
  const bool embedded_ = false;
  // Its imports and includes, on the heap as Blink's HeapVector holds them,
  // where the collector can trace them while the main thread adds one.
  HeapVector<XSLStyleSheet> children_;
  // Whether libxslt has been given it: a root sheet from the start, a child
  // once libxslt has asked for it.
  bool processed_ = true;
  raw_ptr<xmlDoc> stylesheet_doc_ = nullptr;
  bool stylesheet_doc_taken_ = false;
  bool compilation_failed_ = false;
  const cppgc::Member<XSLStyleSheet> parent_style_sheet_;
  const cppgc::Member<Document> owner_document_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XSL_STYLE_SHEET_H_
