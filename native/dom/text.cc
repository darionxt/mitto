// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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

#include "mitto/dom/text.h"

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_text.h"
#include "mitto/dom/attached_traversals.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
Text* Text::Create(const std::u16string& data) {
  return Create(Window::Current().GetDocument(), data);
}

// static
Text* Text::Create(Document& document, const std::u16string& data) {
  return bindings::MakeGarbageCollected<Text>(document, data);
}

// static
Text* Text::CreateEditingText(Document& document, const std::u16string& data) {
  Text* const text = Create(document, data);
  text->is_editing_text_ = true;
  return text;
}

Text::Text(Document& document, const std::u16string& data)
    : CharacterData(document, data) {}

const bindings::WrapperTypeInfo* Text::GetWrapperTypeInfo() const {
  return &bindings::V8Text::kWrapperTypeInfo;
}

Node::InsertionNotificationRequest Text::InsertedInto(Node& insertion_point) {
  if (insertion_point.IsConnected() && Length()) {
    if (PaintTiming* const timing = GetDocument().GetPaintTiming()) {
      frame_of_first_paint_ = timing->DidInsertContent();
    }
  }
  return CharacterData::InsertedInto(insertion_point);
}

void Text::DidGetData() {
  PaintTiming* const timing =
      IsConnected() ? GetDocument().GetPaintTiming() : nullptr;
  if (timing) {
    frame_of_first_paint_ = timing->DidInsertContent();
  }
}

Text* Text::SplitText(uint32_t offset,
                      bindings::ExceptionState& exception_state) {
  if (offset > Length()) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        base::StrCat({"The offset ", base::NumberToString(offset),
                      " is larger than the Text node's length."}));
    return nullptr;
  }
  // Blink's order: the data goes, which the observers hear of first, the new
  // node goes in after this one, and then the live ranges past the offset
  // move into it, as the DOM standard's "split a Text node" moves them.
  Text* const next = CloneWithData(GetDocument(), Data().substr(offset));
  Node* const parent = ParentNode();
  if (!parent) {
    // Blink's SetDataWithoutUpdate() and DidModifyData(), which leave the
    // change out of the document's tree version with no parent, and its
    // Document::DidRemoveText(), which moves the live ranges past the offset
    // back to it, as the DOM standard's "replace data" moves them.
    const uint32_t length = Length();
    TruncateParentlessDataWithoutUpdate(offset);
    if (AttachedTraversals* const traversals =
            GetDocument().ExistingTraversals()) {
      traversals->DidReplaceText(*this, offset, length - offset,
                                 /*added=*/0);
    }
    return next;
  }
  SetDataWithoutUpdate(Data().substr(0, offset));
  // DidModifyData(): the parent hears of the shorter data before the new node
  // goes in, as a textarea's value clamps its selection to it.
  parent->ChildrenChanged(ChildrenChangeType::kTextChanged, *this,
                          /*by_parser=*/false);
  if (Node* const sibling = NextSibling()) {
    parent->ParserInsertBefore(next, *sibling);
  } else {
    parent->ParserAppendChild(next);
  }
  if (AttachedTraversals* const traversals =
          GetDocument().ExistingTraversals()) {
    traversals->DidSplitText(*this, *next, offset);
  }
  if (FrameSelection* const selection =
          GetDocument().ExistingFrameSelection()) {
    selection->DidSplitTextNode(*this);
  }
  return next;
}

std::u16string Text::WholeText() const {
  // The data of the Text nodes next to this one with no other node between.
  const Node* start = this;
  while (start->PreviousSibling() && start->PreviousSibling()->IsTextNode()) {
    start = start->PreviousSibling();
  }
  std::u16string text;
  for (const Node* node = start; node && node->IsTextNode();
       node = node->NextSibling()) {
    text += static_cast<const Text*>(node)->Data();
  }
  return text;
}

Node* Text::CloneWithoutChildren(Document& document) const {
  return CloneWithData(document, Data());
}

Text* Text::CloneWithData(Document& document,
                          const std::u16string& data) const {
  return Create(document, data);
}

uint16_t Text::GetNodeType() const {
  return kTextNode;
}

std::u16string Text::NodeName() const {
  return u"#text";
}

}  // namespace mitto
