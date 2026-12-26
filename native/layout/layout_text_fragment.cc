// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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

#include "mitto/layout/layout_text_fragment.h"

#include <algorithm>
#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

std::u16string Substring(std::u16string_view text,
                         uint32_t start,
                         uint32_t length) {
  return std::u16string(
      text.substr(std::min<size_t>(start, text.size()), length));
}

}  // namespace

LayoutTextFragment::LayoutTextFragment(Node* node,
                                       std::u16string_view text,
                                       uint32_t start_offset,
                                       uint32_t length)
    : LayoutText(node, Substring(text, start_offset, length)),
      start_(start_offset),
      fragment_length_(length),
      content_string_(text) {
  AddType(kTextFragment);
}

LayoutTextFragment::~LayoutTextFragment() = default;

// static
LayoutTextFragment* LayoutTextFragment::Create(Node* node,
                                               std::u16string_view text,
                                               uint32_t start_offset,
                                               uint32_t length) {
  return bindings::MakeGarbageCollected<LayoutTextFragment>(
      node, text, start_offset, length);
}

// static
LayoutTextFragment* LayoutTextFragment::CreateAnonymous(
    Document& document,
    std::u16string_view text,
    uint32_t start,
    uint32_t length) {
  LayoutTextFragment* const fragment = Create(nullptr, text, start, length);
  fragment->SetDocumentForAnonymous(document);
  return fragment;
}

// static
LayoutTextFragment* LayoutTextFragment::CreateAnonymous(
    Document& document,
    std::u16string_view text) {
  return CreateAnonymous(document, text, 0, static_cast<uint32_t>(text.size()));
}

const char* LayoutTextFragment::GetName() const {
  return "LayoutTextFragment";
}

uint32_t LayoutTextFragment::TextStartOffset() const {
  return Start();
}

const std::u16string& LayoutTextFragment::CompleteText() const {
  const Text* const text = AssociatedTextNode();
  return text ? text->Data() : ContentString();
}

void LayoutTextFragment::SetContentString(std::u16string text) {
  content_string_ = text;
  SetText(std::move(text));
}

void LayoutTextFragment::TextDidChange() {
  LayoutText::TextDidChange();
  start_ = 0;
  fragment_length_ = static_cast<uint32_t>(TransformedText().size());
  // Blink's rest of a text then has its pseudo-element cut the text again, so
  // that the first letter is the new one's.
}

void LayoutTextFragment::SetTextFragment(std::u16string text,
                                         uint32_t start,
                                         uint32_t length) {
  // Not TextDidChange(), which would take the place of the whole text. As in
  // Blink, the transformed text is what differs, so that the same text with a
  // transform is transformed again, from the start the part had until now.
  if (TransformedText() != text) {
    SetTextInternal(std::move(text));
    LayoutText::TextDidChange();
  }
  start_ = start;
  fragment_length_ = length;
}

UChar32 LayoutTextFragment::PreviousCharacter() const {
  if (Start()) {
    const std::u16string& original = CompleteText();
    if (Start() <= original.size()) {
      // The whole of a supplementary character, as with Blink's
      // CapitalizeAfterSupplementaryCharacterFix, which 157 has.
      size_t offset = Start();
      UChar32 character = 0;
      U16_PREV(original, 0, offset, character);
      return character;
    }
  }
  return LayoutText::PreviousCharacter();
}

const Text* LayoutTextFragment::AssociatedTextNode() const {
  // Blink looks at the ::first-letter pseudo-element first. The first letter's
  // part, which has no node, takes the text node of the rest after it, and
  // the pseudo-element is not here yet.
  const Node* const node = GetNode();
  if (!node || !node->IsTextNode()) {
    return nullptr;
  }
  return static_cast<const Text*>(node);
}

const Node* LayoutTextFragment::NodeOfText() const {
  return AssociatedTextNode();
}

const LayoutObject* AssociatedLayoutObjectOf(const Node& node,
                                             uint32_t offset_in_node,
                                             LayoutObjectSide object_side) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  const auto* const fragment = DynamicTo<LayoutTextFragment>(layout_object);
  if (!node.IsTextNode() || !fragment ||
      !fragment->IsRemainingTextLayoutObject()) {
    return layout_object;
  }
  if (fragment->FragmentLength()) {
    const uint32_t threshold =
        object_side == LayoutObjectSide::kRemainingTextIfOnBoundary
            ? fragment->Start()
            : fragment->Start() + 1;
    if (offset_in_node >= threshold) {
      return fragment;
    }
  }
  // Blink's GetFirstLetterPart(), which nothing makes yet.
  return nullptr;
}

}  // namespace mitto
