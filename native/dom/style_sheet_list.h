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
//
// StyleSheetList: the style sheets of a document or a shadow tree, in the order
// of the elements that they came with.
//
// Upstream: third_party/blink/renderer/core/css/style_sheet_list.h
// Upstream: third_party/blink/renderer/core/css/style_sheet_list.cc
// Upstream: third_party/blink/renderer/core/css/style_sheet_candidate.cc
// Upstream: third_party/blink/renderer/core/css/style_sheet_collection.cc

#ifndef MITTO_DOM_STYLE_SHEET_LIST_H_
#define MITTO_DOM_STYLE_SHEET_LIST_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CSSStyleSheet;
class Document;
class Node;
class StyleSheet;

// https://drafts.csswg.org/cssom/#the-stylesheetlist-interface
class StyleSheetList final : public bindings::ScriptWrappable {
 public:
  // That of the tree of `tree_root`, a document or a shadow root.
  explicit StyleSheetList(Node& tree_root);
  ~StyleSheetList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. A name gives the sheet of the style element
  // of that ID, as Blink has it and the CSSOM does not.
  uint32_t Length();
  StyleSheet* Item(uint32_t index);
  CSSStyleSheet* AnonymousNamedGetter(const std::u16string& name) const;
  bool NamedPropertyQuery(const std::u16string& name) const;

  // StyleSheetCollection::PrepareUpdateActiveStyleSheets(): those that apply if
  // their media match, in the order of the cascade.
  HeapValueVector<cppgc::Member<CSSStyleSheet>> ActiveStyleSheets();

  // Document::DidChangeStyleSheets() and DidChangeStyleSheetCandidates(), of
  // this tree: what it has is collected again when next asked for.
  void DidChangeStyleSheets() { is_current_ = false; }
  void DidChangeCandidates() {
    has_current_candidates_ = false;
    is_current_ = false;
  }

 private:
  // The sheets of the tree's nodes, but for those of links that still load.
  HeapValueVector<cppgc::Member<CSSStyleSheet>> CollectStyleSheets();
  // Finds the tree's `style` and `link` elements and its processing
  // instructions anew once one came or went, so that a change of a rule alone
  // does not walk the tree.
  void UpdateCandidates();
  // Collects the sheets anew once a change came to them.
  void Update();

  const cppgc::Member<Node> tree_root_;
  // TreeScopeStyleSheetCollection::style_sheet_candidate_nodes_, in the order
  // of the tree.
  HeapVector<Node, cppgc::WeakMember<Node>> candidates_;
  bool has_current_candidates_ = false;
  HeapVector<CSSStyleSheet> sheets_;
  // The document that `sheets_` were collected in, null before that.
  cppgc::WeakMember<Document> document_;
  bool is_current_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_SHEET_LIST_H_
