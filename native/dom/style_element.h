// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. ALl rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
//           (C) 2007 Rob Buis (buis@kde.org)
// Copyright (C) 2006, 2007 Rob Buis
// Copyright (C) 2008 Apple, Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What an HTML and an SVG style element have in common, as Blink's
// StyleElement has it. The Runtime has no style yet (roadmap, M9): an
// element's sheet is what a page reads and changes, and what its @import rules
// fetch, holding back scripts, rendering or the parser as the element's place
// says, and the element hears once they have all ended. The
// Content-Security-Policies of its execution context check its text first, and
// one that they refuse makes no sheet.
//
// Upstream: third_party/blink/renderer/core/css/style_element.h
// Upstream: third_party/blink/renderer/core/css/style_element.cc
// Upstream: third_party/blink/renderer/core/css/pending_sheet_type.cc
// Upstream: third_party/blink/renderer/core/css/style_engine.cc

#ifndef MITTO_DOM_STYLE_ELEMENT_H_
#define MITTO_DOM_STYLE_ELEMENT_H_

#include <optional>
#include <string>

#include "mitto/dom/document.h"
#include "mitto/dom/style_sheet_contents.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CSSStyleSheet;
class ContentSecurityPolicy;
class Element;
class Node;

class StyleElement : public StyleSheetOwner {
 public:
  // `element` as a style element, HTML's or SVG's, or null for any other.
  static StyleElement* From(Element& element);

  void Trace(cppgc::Visitor* visitor) const override;

  // The members of both interfaces. Its sheet is disabled, not the element,
  // which has no such attribute, so without one there is nothing to disable.
  bool Disabled() const;
  void SetDisabled(bool disabled);
  CSSStyleSheet* Sheet() const { return sheet_.Get(); }

  // A parser made it: its sheet waits for the end of its text, and blocks
  // scripts. Its text starts where the parser is, unless a write() runs, as
  // start_position_ takes it.
  void SetCreatedByParser();
  // StyleElement::FinishParsingChildren(), then the element's event if the
  // policies refused the text: the parser has put in all of it.
  void FinishParsingText();

  // StyleSheetOwner:
  bool SheetLoaded(bool error) override;
  void SetToPendingState() override;
  void DidLoadImportOfCopy() override;

 protected:
  virtual Element& StyleNode() = 0;
  // NotifyLoadedSheetAndAllCriticalSubresources(): the sheet and its imports
  // have loaded, or one failed, or the policies refused the text.
  virtual void NotifyLoadedSheet(bool error) = 0;
  // HTMLElement::IsPotentiallyRenderBlocking(), which no SVG element is.
  virtual bool IsPotentiallyRenderBlocking() const;

  bool CreatedByParser() const { return created_by_parser_; }

  // What the element's own of these tell it, after they have run the base
  // class's.
  void DidInsert();
  void DidRemove(Node& insertion_point);
  void DidChangeChildren();
  // The title, media and type attributes of no namespace.
  void DidChangeAttribute(const std::u16string& local_name,
                          const std::u16string* new_value);
  // BlockingAttributeChanged().
  void DidChangeBlocking();

 private:
  // What StyleElement::Process() gives: whether the policies refused the
  // text.
  enum class ProcessingResult { kSuccessful, kFatalError };
  // StyleElement::Process(): a sheet of its text, in place of the one it
  // had, for an element in a document, unless the policies refuse the text.
  ProcessingResult Process();
  // Process(), and error at the element if the policies refused its text, as
  // the elements' callers of StyleElement do.
  void ProcessAndNotify();
  // CreateSheetOrModule()'s check: whether `csp`, the policies of the
  // element's execution context, let `text` apply, as a classic style
  // element's, which Blink's style-src and its fallbacks check, with the
  // element's nonce.
  bool AllowInlineStyle(ContentSecurityPolicy& csp, const std::u16string& text);
  // StyleElement::ClearSheet().
  void ClearSheet();
  // Whether its sheet is being made, or an import of it still loads.
  bool IsLoading() const;

  cppgc::Member<CSSStyleSheet> sheet_;
  Document::PendingSheetType pending_sheet_type_ =
      Document::PendingSheetType::kNone;
  bool created_by_parser_ = false;
  bool has_finished_parsing_children_ = true;
  // Where the parser was as it made the element, which a violation names, none
  // for one that it did not make or made in a write().
  std::optional<MarkupPosition> start_position_;
  bool loading_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_ELEMENT_H_
