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

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/first_letter_pseudo_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/style/computed_style_constants.h"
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

void LayoutTextFragment::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(first_letter_pseudo_element_);
  LayoutText::Trace(visitor);
}

void LayoutTextFragment::WillBeDestroyed() {
  if (is_remaining_text_layout_object_ && first_letter_pseudo_element_) {
    first_letter_pseudo_element_->ClearRemainingTextLayoutObject();
  }
  first_letter_pseudo_element_ = nullptr;
  LayoutText::WillBeDestroyed();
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

  // If we're the remaining text from a first letter then we have to tell the
  // first letter pseudo-element to reattach itself so it can re-calculate the
  // correct first-letter settings.
  if (IsRemainingTextLayoutObject()) {
    DCHECK(GetFirstLetterPseudoElement());
    GetFirstLetterPseudoElement()->UpdateTextFragments();
  }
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

// If this is the layoutObject for a first-letter pseudoNode then we have to
// look at the node for the remaining text to find our content.
const LayoutText* LayoutTextFragment::GetFirstLetterPart() const {
  if (!is_remaining_text_layout_object_) {
    return nullptr;
  }
  const LayoutObject* const first_letter_container =
      GetFirstLetterPseudoElement()->GetLayoutObject();
  const LayoutObject* const child = first_letter_container->SlowFirstChild();
  DCHECK_EQ(child, first_letter_container->SlowLastChild());
  return To<LayoutTextFragment>(child);
}

const Text* LayoutTextFragment::AssociatedTextNode() const {
  const Node* node = GetFirstLetterPseudoElement();
  if (is_remaining_text_layout_object_ || !node) {
    // If we don't have a node, then we aren't part of a first-letter pseudo-
    // element, so use the actual node. Likewise, if we have a node, but
    // we're the remainingTextLayoutObject for a pseudo-element use the real
    // text node.
    node = GetNode();
  }

  if (!node) {
    return nullptr;
  }

  if (node->GetPseudoId() == kPseudoIdFirstLetter) {
    const LayoutObject* const next_layout_object =
        FirstLetterPseudoElement::FirstLetterTextLayoutObject(
            static_cast<const FirstLetterPseudoElement&>(*node));
    if (!next_layout_object) {
      return nullptr;
    }
    node = next_layout_object->GetNode();
  }
  return node && node->IsTextNode() ? static_cast<const Text*>(node) : nullptr;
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
  return fragment->GetFirstLetterPart();
}

}  // namespace mitto
