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
//
// A part of a text in the box tree, as `::first-letter` cuts a text into two:
// its first letter, in the box of the pseudo-element, and the rest. Each lays
// out as a text of its own, and its offsets are those of the node's data.
//
// The first letter's part has no node: it finds its text node through the
// pseudo-element, as the rest after it has that node.
//
// Upstream: third_party/blink/renderer/core/layout/layout_text_fragment.h
// Upstream: third_party/blink/renderer/core/layout/layout_text_fragment.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc

#ifndef MITTO_LAYOUT_LAYOUT_TEXT_FRAGMENT_H_
#define MITTO_LAYOUT_LAYOUT_TEXT_FRAGMENT_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "third_party/icu/source/common/unicode/umachine.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class FirstLetterPseudoElement;
class Node;
class Text;

class LayoutTextFragment : public LayoutText {
 public:
  // The part of `text` of `length` characters from `start_offset`.
  LayoutTextFragment(Node* node,
                     std::u16string_view text,
                     uint32_t start_offset,
                     uint32_t length);
  ~LayoutTextFragment() override;

  static LayoutTextFragment* Create(Node* node,
                                    std::u16string_view text,
                                    uint32_t start_offset,
                                    uint32_t length);
  static LayoutTextFragment* CreateAnonymous(Document& document,
                                             std::u16string_view text);
  static LayoutTextFragment* CreateAnonymous(Document& document,
                                             std::u16string_view text,
                                             uint32_t start,
                                             uint32_t length);

  void Trace(cppgc::Visitor* visitor) const override;

  const char* GetName() const override;

  uint32_t Start() const { return start_; }
  uint32_t FragmentLength() const { return fragment_length_; }
  uint32_t TextStartOffset() const override;

  // Takes all of `text`.
  void SetContentString(std::u16string text);
  const std::u16string& ContentString() const { return content_string_; }
  // The text that it is a part of: its text node's data, or else the content
  // string.
  const std::u16string& CompleteText() const;

  // Takes `text` as the part from `start` of `length` characters, as
  // `::first-letter` cuts its text again, and keeps that place.
  void SetTextFragment(std::u16string text, uint32_t start, uint32_t length);

  void SetFirstLetterPseudoElement(FirstLetterPseudoElement* element) {
    first_letter_pseudo_element_ = element;
  }
  FirstLetterPseudoElement* GetFirstLetterPseudoElement() const {
    return first_letter_pseudo_element_.Get();
  }

  void SetIsRemainingTextLayoutObject(bool is_remaining_text) {
    is_remaining_text_layout_object_ = is_remaining_text;
  }
  // Whether it is the rest of the text after the first letter.
  bool IsRemainingTextLayoutObject() const {
    return is_remaining_text_layout_object_;
  }

  const LayoutText* GetFirstLetterPart() const override;

  // The text node whose data it is a part of, or null.
  const Text* AssociatedTextNode() const;

 protected:
  void WillBeDestroyed() override;

 private:
  UChar32 PreviousCharacter() const override;
  void TextDidChange() override;
  const Node* NodeOfText() const override;

  uint32_t start_;
  uint32_t fragment_length_;
  bool is_remaining_text_layout_object_ = false;
  std::u16string content_string_;
  cppgc::Member<FirstLetterPseudoElement> first_letter_pseudo_element_;
};

template <>
struct DowncastTraits<LayoutTextFragment> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsText() && To<LayoutText>(object).IsTextFragment();
  }
  static bool AllowFrom(const LayoutText& text) {
    return text.IsTextFragment();
  }
};

// Which of the two texts that `::first-letter` cuts a node's text into has the
// place between them.
enum class LayoutObjectSide {
  kRemainingTextIfOnBoundary,
  kFirstLetterIfOnBoundary
};

// The box that shows what is at `offset_in_node` in `node`: its own, or for a
// text the first letter's, and null if there is none.
const LayoutObject* AssociatedLayoutObjectOf(
    const Node& node,
    uint32_t offset_in_node,
    LayoutObjectSide object_side =
        LayoutObjectSide::kRemainingTextIfOnBoundary);

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_TEXT_FRAGMENT_H_
