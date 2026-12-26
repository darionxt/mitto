// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/editing/testing/selection_sample.cc
// Upstream: third_party/blink/renderer/core/editing/position.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc

#include "mitto/test/dom/editing_document.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace {

void TakeMarksOf(CharacterData& node, SelectionInDomTree& selection) {
  std::optional<uint32_t> anchor_offset;
  std::optional<uint32_t> focus_offset;
  std::u16string data;
  for (const char16_t code_unit : node.Data()) {
    if (code_unit == '^') {
      CHECK(!anchor_offset);
      anchor_offset = static_cast<uint32_t>(data.size());
    } else if (code_unit == '|') {
      CHECK(!focus_offset);
      focus_offset = static_cast<uint32_t>(data.size());
    } else {
      data += code_unit;
    }
  }
  if (!anchor_offset && !focus_offset) {
    return;
  }

  Node* container = &node;
  if (data.empty()) {
    container = node.ParentNode();
    const uint32_t index = NodeTraversal::Index(node);
    container->ParserRemoveChild(node);
    if (anchor_offset) {
      anchor_offset = index;
    }
    if (focus_offset) {
      focus_offset = index;
    }
  } else {
    node.SetData(data);
  }
  if (anchor_offset) {
    CHECK(selection.anchor.IsNull());
    selection.anchor = Position(container, *anchor_offset);
  }
  if (focus_offset) {
    CHECK(selection.focus.IsNull());
    selection.focus = Position(container, *focus_offset);
  }
}

// Takes the marks out of what is in `parent`, first out of its shadow tree.
void TakeMarksIn(Node& parent, SelectionInDomTree& selection) {
  if (parent.IsElementNode()) {
    if (ShadowRoot* const shadow_root =
            static_cast<Element&>(parent).GetShadowRoot()) {
      TakeMarksIn(*shadow_root, selection);
    }
  }
  for (Node* child = parent.FirstChild(); child;) {
    Node* const next = child->NextSibling();
    if (child->IsCharacterDataNode()) {
      TakeMarksOf(static_cast<CharacterData&>(*child), selection);
    } else {
      TakeMarksIn(*child, selection);
    }
    child = next;
  }
}

// The marks of `selection`, whose places are offsets in their containers, that
// are at `offset` in `container`.
std::string MarksAt(const Node& container,
                    uint32_t offset,
                    const SelectionInDomTree& selection) {
  const Position position(container, offset);
  if (selection.focus == position) {
    return "|";
  }
  return selection.anchor == position ? "^" : "";
}

std::string MarkupOf(const std::u16string& data,
                     const Node& text,
                     const SelectionInDomTree& selection) {
  std::string markup;
  size_t start = 0;
  for (size_t i = 0; i <= data.size(); ++i) {
    const std::string marks =
        MarksAt(text, static_cast<uint32_t>(i), selection);
    if (!marks.empty() || i == data.size()) {
      markup +=
          base::UTF16ToUTF8(std::u16string_view(data).substr(start, i - start));
      markup += marks;
      start = i;
    }
  }
  return markup;
}

std::string MarkupIn(const Node& parent, const SelectionInDomTree& selection) {
  std::string markup;
  uint32_t index = 0;
  for (const Node* child = parent.FirstChild(); child;
       child = child->NextSibling()) {
    markup += MarksAt(parent, index++, selection);
    if (child->IsTextNode()) {
      markup += MarkupOf(static_cast<const CharacterData*>(child)->Data(),
                         *child, selection);
    }
    if (!child->IsElementNode()) {
      continue;
    }
    const std::string name =
        base::UTF16ToUTF8(static_cast<const Element*>(child)->LocalName());
    if (name == "style") {
      continue;
    }
    base::StrAppend(&markup, {"<", name, ">"});
    if (name != "br" && name != "img" && name != "input") {
      base::StrAppend(&markup, {MarkupIn(*child, selection), "</", name, ">"});
    }
  }
  return markup + MarksAt(parent, index, selection);
}

template <typename PositionType>
std::string DumpPosition(const PositionType& position) {
  if (position.IsNull()) {
    return "null";
  }
  std::string anchor;
  switch (position.AnchorType()) {
    case PositionAnchorType::kOffsetInAnchor:
      anchor = base::StrCat(
          {"offsetInAnchor[",
           base::NumberToString(position.OffsetInContainerNode()), "]"});
      break;
    case PositionAnchorType::kBeforeAnchor:
      anchor = "beforeAnchor";
      break;
    case PositionAnchorType::kAfterAnchor:
      anchor = "afterAnchor";
      break;
    case PositionAnchorType::kAfterChildren:
      anchor = "afterChildren";
      break;
  }
  return base::StrCat({Dump(position.AnchorNode()), "@", anchor});
}

}  // namespace

EditingDocument::EditingDocument(std::u16string_view body)
    : document_(base::StrCat({u"<!DOCTYPE html><body>", body})),
      window_(*document_) {
  // Blink's tests set the mode of a document without a doctype.
  document_->ParserRemoveChild(*document_->FirstChild());
  TakeMarksIn(*document_->Body(), selection_);
  if (selection_.anchor.IsNull()) {
    selection_.anchor = selection_.focus;
  }
  // As an update of a page's layout tree does for the text fields that it
  // finds.
  for (Node* node = document_->FirstChild(); node;
       node = node->NextInTree(&*document_)) {
    if (!node->IsElementNode()) {
      continue;
    }
    if (TextControlElement* const control =
            AsTextControl(static_cast<Element&>(*node))) {
      control->EnsureInnerEditorElement();
    }
  }
  tree_ =
      bindings::MakeGarbageCollected<BoxTree>(*document_, document_.Engine());
  UpdateLayout();
}

EditingDocument::~EditingDocument() = default;

void EditingDocument::UpdateLayout() const {
  tree_->Update();
  tree_->Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
}

std::string EditingDocument::Markup(const SelectionInDomTree& selection) const {
  return MarkupIn(*document_->Body(),
                  SelectionInDomTree{selection.anchor.ToOffsetInAnchor(),
                                     selection.focus.ToOffsetInAnchor()});
}

std::string EditingDocument::Markup(const Position& caret) const {
  return Markup(SelectionInDomTree{caret, caret});
}

std::string EditingDocument::Markup(const PositionInFlatTree& caret) const {
  return Markup(ToPositionInDomTree(caret));
}

ShowingWindow::ShowingWindow(Document& document)
    : timers_(v8::Isolate::GetCurrent(), v8::Local<v8::Context>()),
      window_(Window::Create()) {
  window_->SetTimers(&timers_);
  window_->SetDocument(&document);
}

ShowingWindow::~ShowingWindow() {
  window_->SetTimers(nullptr);
}

std::string Dump(const Node* node) {
  if (!node) {
    return "null";
  }
  const std::string name = base::UTF16ToUTF8(node->NodeName());
  if (node->IsTextNode()) {
    return base::StrCat(
        {name, " \"",
         base::UTF16ToUTF8(static_cast<const CharacterData*>(node)->Data()),
         "\""});
  }
  if (node->IsElementNode()) {
    if (const std::optional<std::u16string> id =
            static_cast<const Element*>(node)->GetAttribute(u"id")) {
      return base::StrCat({name, " id=\"", base::UTF16ToUTF8(*id), "\""});
    }
  }
  return name;
}

std::string Dump(const Position& position) {
  return DumpPosition(position);
}

std::string Dump(const PositionInFlatTree& position) {
  return DumpPosition(position);
}

std::string Dump(const SelectionInDomTree& selection) {
  return base::StrCat({Dump(selection.anchor), ", ", Dump(selection.focus)});
}

std::string Dump(const SelectionInFlatTree& selection) {
  return base::StrCat({Dump(selection.anchor), ", ", Dump(selection.focus)});
}

}  // namespace mitto
