// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
//           (C) 2007 Rob Buis (buis@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. ALl rights reserved.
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

#include "mitto/dom/style_element.h"

#include <string_view>

#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_style_element.h"
#include "mitto/dom/media_list.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/svg_style_element.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"

namespace mitto {

// static
StyleElement* StyleElement::From(Element& element) {
  if (element.HasHTMLTagName(u"style")) {
    return static_cast<HTMLStyleElement*>(&element);
  }
  if (element.NamespaceURI() == html_names::kSvgNamespace &&
      element.LocalName() == u"style") {
    return static_cast<SVGStyleElement*>(&element);
  }
  return nullptr;
}

void StyleElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(sheet_);
}

bool StyleElement::Disabled() const {
  return sheet_ && sheet_->Disabled();
}

void StyleElement::SetDisabled(bool disabled) {
  if (sheet_) {
    sheet_->SetDisabled(disabled);
  }
}

void StyleElement::SetCreatedByParser() {
  created_by_parser_ = true;
  has_finished_parsing_children_ = false;
  start_position_ = StyleNode().GetDocument().ParserPositionOutsideWrite();
}

void StyleElement::FinishParsingText() {
  const ProcessingResult result = Process();
  has_finished_parsing_children_ = true;
  if (result == ProcessingResult::kFatalError) {
    NotifyLoadedSheet(/*error=*/true);
  }
}

bool StyleElement::IsPotentiallyRenderBlocking() const {
  return false;
}

void StyleElement::DidInsert() {
  Element& element = StyleNode();
  if (!element.IsConnected()) {
    return;
  }
  element.GetDocument().DidChangeStyleSheetCandidates(element.TreeRoot());
  // StyleElement::ProcessStyleSheet(): one the parser makes waits for the end
  // of its text.
  if (has_finished_parsing_children_) {
    ProcessAndNotify();
  }
}

void StyleElement::DidRemove(Node& insertion_point) {
  if (!insertion_point.IsConnected()) {
    return;
  }
  Element& element = StyleNode();
  element.GetDocument().DidChangeStyleSheetCandidates(
      element.IsInShadowTree() ? element.TreeRoot()
                               : insertion_point.TreeRoot());
  if (sheet_) {
    ClearSheet();
  }
}

void StyleElement::DidChangeChildren() {
  if (has_finished_parsing_children_) {
    ProcessAndNotify();
  }
}

void StyleElement::DidChangeAttribute(const std::u16string& local_name,
                                      const std::u16string* new_value) {
  Element& element = StyleNode();
  if (local_name == u"title") {
    if (sheet_ && element.IsInDocumentTree()) {
      sheet_->SetTitle(new_value ? *new_value : std::u16string());
    }
  } else if (local_name == u"media") {
    // StyleElement::MediaAttributeChanged(), which fetches nothing.
    if (sheet_ && element.IsConnected() &&
        element.GetDocument().IsCurrentDocumentOfItsWindow()) {
      sheet_->SetMediaQueries(
          ParseMediaText(new_value ? *new_value : std::u16string()));
    }
  } else if (local_name == u"type") {
    // StyleElement::ChildrenChanged().
    if (has_finished_parsing_children_) {
      Process();
    }
  }
}

void StyleElement::DidChangeBlocking() {
  // A sheet that a script inserted, and that no longer asks to block
  // rendering, blocks nothing more.
  if (pending_sheet_type_ ==
          Document::PendingSheetType::kDynamicRenderBlocking &&
      !IsPotentiallyRenderBlocking()) {
    Element& element = StyleNode();
    element.GetDocument().RemovePendingBlockingSheet(element,
                                                     pending_sheet_type_);
    pending_sheet_type_ = Document::PendingSheetType::kNonBlocking;
  }
}

void StyleElement::ProcessAndNotify() {
  if (Process() == ProcessingResult::kFatalError) {
    NotifyLoadedSheet(/*error=*/true);
  }
}

bool StyleElement::AllowInlineStyle(ContentSecurityPolicy& csp,
                                    const std::u16string& text) {
  Element& element = StyleNode();
  ContentSecurityPolicy::ContextLocation location;
  if (start_position_) {
    location = {.url = element.GetDocument().url(),
                .line = start_position_->line + 1,
                .column = start_position_->column + 1};
  }
  return csp.AllowInline(ContentSecurityPolicy::InlineType::kStyle, &element,
                         text, element.Nonce(), location);
}

StyleElement::ProcessingResult StyleElement::Process() {
  Element& element = StyleNode();
  if (!element.IsConnected()) {
    return ProcessingResult::kSuccessful;
  }
  Document& document = element.GetDocument();
  // StyleElement::CreateSheetOrModule(). A Page has no declarative CSS
  // modules, which Chrome 157 does not enable, so the policies check only
  // its text as style, whatever its type. CSP is bypassed for style elements
  // in user agent shadow DOM, of which a Page has none. A document of no
  // execution context, such as one whose window has gone on to another or
  // been closed, has no policies to ask and refuses it, but for that of an SVG
  // file, which Blink gives a window of its own.
  const std::u16string* type = element.FindAttribute(u"type");
  const bool is_css = !type || type->empty() ||
                      base::EqualsCaseInsensitiveASCII(*type, u"text/css");
  Window* const context = document.ExecutionContextWindow();
  ContentSecurityPolicy* const csp =
      context ? context->GetContentSecurityPolicy() : nullptr;
  const bool asks_policies = csp && !csp->GetParsedPolicies().empty();
  // A sheet of another type that no policy checks reads none of its text.
  std::u16string text;
  if (is_css || asks_policies) {
    text = element.ChildTextContent();
  }
  const bool passes_content_security_policy_checks =
      (context && (!asks_policies || AllowInlineStyle(*csp, text))) ||
      document.IsSvgResource();
  if (sheet_) {
    ClearSheet();
  }
  if (!passes_content_security_policy_checks || !is_css) {
    return passes_content_security_policy_checks
               ? ProcessingResult::kSuccessful
               : ProcessingResult::kFatalError;
  }
  const std::u16string* media = element.FindAttribute(u"media");
  const bool media_matches = !media || MediaAttributeMatches(document, *media);
  // ComputePendingSheetTypeAndRenderBlockingBehavior(), as a link's sheet
  // has it. A document of no window, as DOMParser's, has no scripts or
  // rendering to hold back, and its parser goes on past a sheet whose import
  // waits, as in Chrome.
  Document::PendingSheetType sheet_type =
      Document::PendingSheetType::kNonBlocking;
  bool render_blocking = false;
  if (media_matches && document.DefaultView()) {
    if (created_by_parser_) {
      HTMLElement* const body = document.Body();
      sheet_type = Document::PendingSheetType::kBlocking;
      render_blocking = !body || !body->IsInclusiveAncestorOf(element);
    } else if (IsPotentiallyRenderBlocking()) {
      sheet_type = Document::PendingSheetType::kDynamicRenderBlocking;
      render_blocking = true;
    }
  }
  pending_sheet_type_ = sheet_type;
  // StyleEngine::CreateSheet(): the sheet counts as pending before it
  // parses, and its imports resolve against the document's URL and go with
  // the document's referrer and encoding.
  loading_ = true;
  if (sheet_type != Document::PendingSheetType::kNonBlocking) {
    document.AddPendingBlockingSheet(element, sheet_type);
  }
  auto* const contents = bindings::MakeGarbageCollected<StyleSheetContents>(
      document, document.BaseUrl(), GURL(), StyleSheetReferrer(),
      document.Encoding(), this, nullptr);
  sheet_ = bindings::MakeGarbageCollected<CSSStyleSheet>(*contents, element);
  contents->SetRenderBlocking(render_blocking);
  contents->ParseAuthorStyleSheet(text);
  contents->SetInlineStyleSheet(
      document.GetInlineStyleSheetCache().Share(*contents, text));
  const std::u16string* const title = element.FindAttribute(u"title");
  if (title && !title->empty() && !element.IsInShadowTree()) {
    sheet_->SetTitle(*title);
    document.SetPreferredStyleSheetSetNameIfNotSet(*title);
  }
  if (media) {
    sheet_->SetMediaQueries(ParseMediaText(*media));
  }
  loading_ = false;
  contents->CheckLoaded();
  return ProcessingResult::kSuccessful;
}

void StyleElement::ClearSheet() {
  if (sheet_->Contents().IsLoading()) {
    if (pending_sheet_type_ != Document::PendingSheetType::kNonBlocking &&
        pending_sheet_type_ != Document::PendingSheetType::kNone) {
      Element& element = StyleNode();
      element.GetDocument().RemovePendingBlockingSheet(element,
                                                       pending_sheet_type_);
    }
    pending_sheet_type_ = Document::PendingSheetType::kNone;
  }
  CSSStyleSheet* const sheet = sheet_.Get();
  sheet_ = nullptr;
  sheet->ClearOwnerNode();
}

bool StyleElement::IsLoading() const {
  return loading_ || (sheet_ && sheet_->Contents().IsLoading());
}

bool StyleElement::SheetLoaded(bool error) {
  // StyleElement::SheetLoaded(), then the element's events.
  if (IsLoading()) {
    return false;
  }
  Element& element = StyleNode();
  if (pending_sheet_type_ != Document::PendingSheetType::kNonBlocking &&
      pending_sheet_type_ != Document::PendingSheetType::kNone) {
    element.GetDocument().RemovePendingBlockingSheet(element,
                                                     pending_sheet_type_);
  }
  pending_sheet_type_ = Document::PendingSheetType::kNone;
  element.GetDocument().DidChangeStyleSheets(element.TreeRoot());
  NotifyLoadedSheet(error);
  return true;
}

void StyleElement::SetToPendingState() {
  pending_sheet_type_ = Document::PendingSheetType::kBlocking;
  Element& element = StyleNode();
  element.GetDocument().AddPendingBlockingSheet(element, pending_sheet_type_);
}

void StyleElement::DidLoadImportOfCopy() {
  Element& element = StyleNode();
  element.GetDocument().DidLoadImportOfCopy(element.TreeRoot());
}

}  // namespace mitto
