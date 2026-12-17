// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/style_sheet_list.h"

#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/v8_style_sheet_list.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_link_element.h"
#include "mitto/dom/html_style_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

StyleSheetList::StyleSheetList(Node& tree_root) : tree_root_(&tree_root) {}

StyleSheetList::~StyleSheetList() = default;

const bindings::WrapperTypeInfo* StyleSheetList::GetWrapperTypeInfo() const {
  return &bindings::V8StyleSheetList::kWrapperTypeInfo;
}

void StyleSheetList::Trace(cppgc::Visitor* visitor) const {
  ScriptWrappable::Trace(visitor);
  visitor->Trace(tree_root_);
  candidates_.Trace(visitor);
  visitor->Trace(candidates_document_);
  sheets_.Trace(visitor);
  visitor->Trace(document_);
}

uint32_t StyleSheetList::Length() {
  Update();
  return static_cast<uint32_t>(sheets_.size());
}

StyleSheet* StyleSheetList::Item(uint32_t index) {
  Update();
  return index < sheets_.size() ? sheets_[index] : nullptr;
}

CSSStyleSheet* StyleSheetList::AnonymousNamedGetter(
    const std::u16string& name) const {
  Element* const element =
      tree_root_->IsDocumentNode()
          ? static_cast<const Document&>(*tree_root_).GetElementById(name)
          : static_cast<const ShadowRoot&>(*tree_root_).GetElementById(name);
  return element && element->HasHTMLTagName(u"style")
             ? static_cast<HTMLStyleElement*>(element)->Sheet()
             : nullptr;
}

bool StyleSheetList::NamedPropertyQuery(const std::u16string& name) const {
  return AnonymousNamedGetter(name) != nullptr;
}

std::vector<CSSStyleSheet*> StyleSheetList::ActiveStyleSheets() {
  const std::u16string_view preferred_name =
      tree_root_->IsDocumentNode()
          ? tree_root_->GetDocument().PreferredStyleSheetSetName()
          : std::u16string_view();
  std::vector<CSSStyleSheet*> sheets = CollectStyleSheets();
  std::erase_if(sheets, [preferred_name](const CSSStyleSheet* sheet) {
    return !sheet->CanBeActivated(preferred_name);
  });
  return sheets;
}

void StyleSheetList::UpdateCandidates() {
  Node* const root = tree_root_.Get();
  Document& document = root->GetDocument();
  if (candidates_document_ == &document &&
      candidates_version_ == document.StyleSheetCandidatesVersion()) {
    return;
  }
  candidates_document_ = &document;
  candidates_version_ = document.StyleSheetCandidatesVersion();
  candidates_.clear();
  for (Node* node = root; node; node = node->NextInTree(root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    if (element->HasHTMLTagName(u"style") || element->HasHTMLTagName(u"link")) {
      candidates_.push_back(element);
    }
  }
}

std::vector<CSSStyleSheet*> StyleSheetList::CollectStyleSheets() {
  std::vector<CSSStyleSheet*> sheets;
  if (!tree_root_->IsConnected()) {
    return sheets;
  }
  UpdateCandidates();
  for (Element* const element : candidates_.ToVector()) {
    CSSStyleSheet* sheet = nullptr;
    if (!element) {
      continue;
    }
    if (element->HasHTMLTagName(u"style")) {
      sheet = static_cast<HTMLStyleElement*>(element)->Sheet();
    } else {
      auto* const link = static_cast<HTMLLinkElement*>(element);
      sheet = link->IsEnabledAndLoading() ? nullptr : link->Sheet();
    }
    if (sheet) {
      sheets.push_back(sheet);
    }
  }
  return sheets;
}

void StyleSheetList::Update() {
  Document& document = tree_root_->GetDocument();
  // SetNeedsActiveStyleUpdate(): a document that no window shows keeps what its
  // first collection gave.
  if (document_ == &document && (version_ == document.StyleSheetsVersion() ||
                                 !document.IsCurrentDocumentOfItsWindow())) {
    return;
  }
  document_ = &document;
  version_ = document.StyleSheetsVersion();
  sheets_.clear();
  for (CSSStyleSheet* const sheet : CollectStyleSheets()) {
    sheets_.push_back(sheet);
  }
}

}  // namespace mitto
