// Copyright (C) 2000 Peter Kelly (pmk@post.com)
// Copyright (C) 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2008, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// The DOM's ProcessingInstruction node, with the attributes that Chrome reads
// of its data as an XML start tag's: getAttribute() and the rest parse the
// data, and setting or removing one writes the data again, which observers
// hear of as a change of it. An xml-stylesheet processing instruction of XSLT
// that is a child of a frame's document loads its style sheet, which the
// document's transform takes (document_xslt.h), as Blink's does; one of CSS
// loads nothing yet, and the sheet that a script reads is a Known Gap, which
// gives null, as for a processing instruction that is not a style sheet.
//
// Upstream: third_party/blink/renderer/core/dom/processing_instruction.cc
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser.cc

#ifndef MITTO_DOM_PROCESSING_INSTRUCTION_H_
#define MITTO_DOM_PROCESSING_INSTRUCTION_H_

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/dom/character_data.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/style_sheet_contents.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class CSSStyleSheet;
class StyleSheet;
class XSLStyleSheet;

class ProcessingInstruction final : public CharacterData,
                                    public ResourceClient,
                                    public StyleSheetOwner {
 public:
  static ProcessingInstruction* Create(Document& document,
                                       const std::u16string& target,
                                       const std::u16string& data);

  ProcessingInstruction(Document& document,
                        const std::u16string& target,
                        const std::u16string& data);
  ~ProcessingInstruction() override;

  // Blink's Document::IsValidName(): XML's Name production, by the Unicode
  // categories that Blink allows, which createProcessingInstruction() checks
  // the target with.
  static bool IsValidName(std::u16string_view name);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Blink's IsXMLStylesheet(): an xml-stylesheet processing instruction that
  // is a child of a frame's document.
  bool IsXMLStylesheet() const;
  // What CheckStyleSheet() made of its type, when it was last checked: a style
  // sheet of CSS, or of XSLT, which XSLT's being off would leave false.
  bool IsCSS() const { return is_css_; }
  bool IsXSL() const { return is_xsl_; }
  // The style sheet of CSS that it loaded, or null.
  CSSStyleSheet* CssSheet() const { return css_sheet_.Get(); }
  // The XSLT style sheet that it loaded, which a href that only names an
  // element of the document never gives, as Blink's embedded sheet has no
  // tree.
  XSLStyleSheet* XslSheet() const { return xsl_sheet_.Get(); }
  // Whether its sheet, or an import of it, still loads.
  bool IsLoading() const;
  // Whether DocumentXSLT's listener of the document's DOMContentLoaded is its,
  // which it holds while it is an XSLT style sheet of a frame's document.
  bool ListensForXslt() const { return listens_for_xslt_; }
  void SetListensForXslt(bool listens) { listens_for_xslt_ = listens; }

  // The members of the interface.
  const std::u16string& Target() const { return target_; }
  StyleSheet* Sheet() const;
  std::optional<std::u16string> GetAttribute(const std::u16string& name);
  bool HasAttribute(const std::u16string& name);
  void SetAttribute(const std::u16string& name,
                    const std::u16string& value,
                    bindings::ExceptionState& exception_state);
  void RemoveAttribute(const std::u16string& name);
  void ToggleAttribute(const std::u16string& name,
                       std::optional<bool> force,
                       bindings::ExceptionState& exception_state);
  bool HasAttributes();
  std::vector<std::u16string> GetAttributeNames();

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void RemovedFrom(Node& insertion_point) override;

  // ResourceClient's: the style sheet's load has ended.
  void NotifyFinished(Resource& resource) override;

  // StyleSheetOwner's. The sheet of either kind has loaded, or failed, with
  // its imports.
  bool SheetLoaded(bool error) override;
  void SetToPendingState() override;
  void DidLoadImportOfCopy() override;

 protected:
  Node* CloneWithoutChildren(Document& document) const override;
  // CharacterData's: Blink's DidChangeData() marks the attributes for reading
  // again, after any change of the data through the DOM.
  void DidChangeData() override;

 private:
  // Blink's ProcessAttributesIfNeeded(): the data's attributes, read again
  // once the data has changed. None while the data is no list of them.
  void ProcessAttributesIfNeeded();
  // UpdateDataFromAttributes(): name="value" for each, in order.
  void UpdateDataFromAttributes();
  // Blink's CheckStyleSheet(): whether it is a style sheet that loads, of CSS
  // or of XSLT, and its href and charset.
  bool CheckStyleSheet(std::u16string& href, std::u16string& charset);
  // ProcessStylesheet(): its style sheet's load from `href`, which nothing
  // loads for one that only names an element of the document.
  void ProcessStylesheet(const std::u16string& href,
                         const std::u16string& charset);
  void ProcessCssStylesheet(const std::u16string& href,
                            const std::u16string& charset);
  void ProcessXslStylesheet(const std::u16string& href);
  // NotifyFinished() of a sheet of CSS that `url` names, whose `resource` is
  // null for one whose fetch never started.
  void CssSheetFinished(const GURL& url, const Resource* resource);
  // ClearSheet(): lets go of the sheet, which tells it nothing more.
  void ClearSheet();
  // Its style sheet of CSS blocks scripts no more.
  void RemovePendingSheet();
  // UpdateStylesheetIfNeeded(): its sheet goes, and loads again as its data
  // now says.
  void UpdateStylesheetIfNeeded();
  // The load that waits, if any, goes.
  void ClearResource();

  const std::u16string target_;
  std::vector<std::pair<std::u16string, std::u16string>> attributes_;
  // Whether attributes_ is to be read from the data again, as Blink's
  // attributes_dirty_ says: from the start, and after a change of the data
  // through the DOM, but not after one that the attributes made.
  bool attributes_dirty_ = true;
  bool is_css_ = false;
  bool is_xsl_ = false;
  // What its attributes of these names said of the sheet when it was last
  // checked.
  bool alternate_ = false;
  std::u16string title_;
  std::u16string media_;
  bool listens_for_xslt_ = false;
  // Whether its style sheet's load waits, and that load's resource.
  bool loading_ = false;
  cppgc::Member<Resource> resource_;
  // At most one of the two.
  cppgc::Member<CSSStyleSheet> css_sheet_;
  cppgc::Member<XSLStyleSheet> xsl_sheet_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PROCESSING_INSTRUCTION_H_
