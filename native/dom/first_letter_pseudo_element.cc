// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/dom/first_letter_pseudo_element.h
// Upstream: third_party/blink/renderer/core/dom/first_letter_pseudo_element.cc

#include "mitto/dom/first_letter_pseudo_element.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/text.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_object_factory.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/text/character_break_iterator.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

constexpr char16_t kNoBreakSpace = 0x00A0;

// The character from `offset`, the whole of a supplementary one.
UChar32 CodePointAt(std::u16string_view string, size_t offset) {
  UChar32 c = 0;
  U16_NEXT(string, offset, string.size(), c);
  return c;
}

// CSS Pseudo-Elements Module Level 4
// https://www.w3.org/TR/css-pseudo-4/#first-letter-pseudo
// "All punctuation—​i.e, characters that belong to the Punctuation (P*)
// Unicode general category [UAX44]—​that precedes the first letter"
bool IsPrecedingPunctuationForFirstLetter(UChar32 c) {
  const int8_t char_category = u_charType(c);
  return char_category == U_CONNECTOR_PUNCTUATION ||
         char_category == U_DASH_PUNCTUATION ||
         char_category == U_START_PUNCTUATION ||
         char_category == U_END_PUNCTUATION ||
         char_category == U_INITIAL_PUNCTUATION ||
         char_category == U_FINAL_PUNCTUATION ||
         char_category == U_OTHER_PUNCTUATION;
}

bool IsPrecedingPunctuationForFirstLetter(std::u16string_view string,
                                          size_t offset) {
  return IsPrecedingPunctuationForFirstLetter(CodePointAt(string, offset));
}

// CSS Pseudo-Elements Module Level 4
// https://www.w3.org/TR/css-pseudo-4/#first-letter-pseudo
// "as any intervening typographic space—​characters belonging to the Zs
// Unicode general category [UAX44] other than U+3000 IDEOGRAPHIC SPACE."
bool IsPrecedingInterveningSpaceForFirstLetter(UChar32 c) {
  return u_charType(c) == U_SPACE_SEPARATOR && c != 0x3000;
}

bool IsPrecedingInterveningSpaceForFirstLetter(std::u16string_view string,
                                               size_t offset) {
  return IsPrecedingInterveningSpaceForFirstLetter(CodePointAt(string, offset));
}

// CSS Pseudo-Elements Module Level 4
// https://www.w3.org/TR/css-pseudo-4/#first-letter-pseudo
// "Any punctuation other than opening punctuation and dashes—​i.e.
// characters that belong to the Punctuation (P*) Unicode general category,
// excluding Open Punctuation (Ps) and Dash Punctuation (Pd)—​that follows
// the first letter"
bool IsFollowingPunctuationForFirstLetter(UChar32 c) {
  const int8_t char_category = u_charType(c);
  return char_category == U_CONNECTOR_PUNCTUATION ||
         char_category == U_END_PUNCTUATION ||
         char_category == U_INITIAL_PUNCTUATION ||
         char_category == U_FINAL_PUNCTUATION ||
         char_category == U_OTHER_PUNCTUATION;
}

bool IsFollowingPunctuationForFirstLetter(std::u16string_view string,
                                          size_t offset) {
  return IsFollowingPunctuationForFirstLetter(CodePointAt(string, offset));
}

// CSS Pseudo-Elements Module Level 4
// https://www.w3.org/TR/css-pseudo-4/#first-letter-pseudo
// "any intervening typographic space—​characters belonging to the Zs
// Unicode general category [UAX44] other than U+3000 IDEOGRAPHIC SPACE or a
// word separator."
bool IsFollowingInterveningSpaceForFirstLetter(UChar32 c) {
  return u_charType(c) == U_SPACE_SEPARATOR && c != 0x3000 && c != 0x0020 &&
         c != 0x00A0 && c != 0x1361 && c != 0x10100 && c != 0x10101 &&
         c != 0x1039F && c != 0x1091F;
}

bool IsFollowingInterveningSpaceForFirstLetter(std::u16string_view string,
                                               size_t offset) {
  return IsFollowingInterveningSpaceForFirstLetter(CodePointAt(string, offset));
}

bool IsNewLine(char16_t c) {
  return c == 0xA || c == 0xD;
}

// WTF's IsSpaceOrNewline(): ASCII whitespace, and above it the characters
// whose bidirectional class is whitespace.
bool IsSpaceOrNewline(char16_t c) {
  return c <= 0x7f ? base::IsAsciiWhitespace(c)
                   : u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
}

bool IsSpace(char16_t c) {
  if (IsNewLine(c)) {
    return false;
  }
  return IsSpaceOrNewline(c);
}

bool IsSpaceForFirstLetter(char16_t c, bool preserve_breaks) {
  return (preserve_breaks ? IsSpace(c) : IsSpaceOrNewline(c)) ||
         c == kNoBreakSpace;
}

bool IsParentInlineLayoutObject(const LayoutObject* layout_object) {
  return layout_object && IsA<LayoutInline>(layout_object->Parent());
}

uint32_t LengthOfGraphemeCluster(std::u16string_view text, uint32_t offset) {
  return text::LengthOfGraphemeCluster(text, offset);
}

// The text that `layout_text` is the whole or a part of. Blink's
// LayoutText::OriginalText() is that of a node, so a counter, which has none
// and is no fragment, gives no first letter.
std::u16string_view CompleteTextOf(const LayoutText& layout_text) {
  if (layout_text.IsCounter()) {
    return {};
  }
  return layout_text.IsTextFragment()
             ? To<LayoutTextFragment>(layout_text).CompleteText()
             : layout_text.OriginalText();
}

}  // namespace

uint32_t FirstLetterPseudoElement::FirstLetterLength(
    std::u16string_view text,
    bool preserve_breaks,
    LeadingPunctuationState& punctuation_state) {
  DCHECK_NE(punctuation_state, LeadingPunctuationState::kFinished);

  uint32_t length = 0;
  const uint32_t text_length = static_cast<uint32_t>(text.size());

  if (text_length == 0) {
    return length;
  }

  // Account for leading spaces first.
  // This is simulating white space collapsing and trimming, but it doesn't
  // quite match the spec in
  // https://drafts.csswg.org/css-text-4/#white-space-rules
  if (punctuation_state == LeadingPunctuationState::kNotStarted) {
    while (length < text_length &&
           IsSpaceForFirstLetter(text[length], preserve_breaks)) {
      length++;
    }
    if (length == text_length) {
      // Only contains spaces.
      return 0;
    }
  }

  // Now account for leading punctuation.
  while (length < text_length &&
         (IsPrecedingPunctuationForFirstLetter(text, length) ||
          (punctuation_state == LeadingPunctuationState::kStarted &&
           IsPrecedingInterveningSpaceForFirstLetter(text, length)))) {
    length += LengthOfGraphemeCluster(text, length);
    punctuation_state = LeadingPunctuationState::kStarted;
  }

  if (length == text_length &&
      punctuation_state == LeadingPunctuationState::kStarted) {
    // Text ends at allowed leading punctuation. Signal that we may continue
    // looking for ::first-letter text in the next text node, including more
    // punctuation.
    return length;
  }

  // Stop allowing leading punctuation.
  punctuation_state = LeadingPunctuationState::kFinished;

  DCHECK_LT(length, text_length);
  if (IsSpaceForFirstLetter(text[length], preserve_breaks) ||
      IsNewLine(text[length])) {
    return 0;
  }

  // Account the next character for first letter.
  length += LengthOfGraphemeCluster(text, length);

  // Keep looking for allowed punctuation and intervening space for the
  // ::first-letter within the same text node. We are allowed to ignore trailing
  // punctuation in following text nodes per spec.
  uint32_t length_with_uncommitted_space = length;
  while (length_with_uncommitted_space < text_length) {
    if (IsFollowingInterveningSpaceForFirstLetter(
            text, length_with_uncommitted_space)) {
      length_with_uncommitted_space +=
          LengthOfGraphemeCluster(text, length_with_uncommitted_space);
    } else if (IsFollowingPunctuationForFirstLetter(
                   text, length_with_uncommitted_space)) {
      length_with_uncommitted_space +=
          LengthOfGraphemeCluster(text, length_with_uncommitted_space);
      length = length_with_uncommitted_space;
    } else {
      break;
    }
  }
  return length;
}

void FirstLetterPseudoElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(remaining_text_layout_object_);
  PseudoElement::Trace(visitor);
}

namespace {

LayoutObject* FirstInFlowInlineDescendantForFirstLetter(LayoutObject& parent) {
  // https://drafts.csswg.org/css-pseudo/#first-text-line:
  //
  // - The first formatted line of a block container that establishes an inline
  //   formatting context represents the inline-level content of its first line
  //   box.
  // - The first formatted line of a block container or multi-column container
  //   that contains block-level content (and is not a table wrapper box) is the
  //   first formatted line of its first in-flow block-level child. If no such
  //   line exists, it has no first formatted line.
  LayoutObject* first_inline = parent.SlowFirstChild();

  while (first_inline) {
    if (first_inline->IsFloatingOrOutOfFlowPositioned()) {
      first_inline = first_inline->NextSibling();
      continue;
    }
    if (first_inline->IsListMarker()) {
      const LayoutObject* list_item = first_inline;
      while (list_item && !list_item->IsLayoutListItem()) {
        DCHECK_NE(list_item, &parent);
        list_item = list_item->Parent();
      }
      // Skip the marker contents, but don't escape the list item.
      first_inline = first_inline->NextInPreOrderAfterChildren(list_item);
      continue;
    }
    if (first_inline->IsInline()) {
      return first_inline;
    }
    if (!first_inline->CanHaveFirstLineOrLetter()) {
      // Block level in-flow displays like flex, grid, and table do not have a
      // first formatted line. Neither do input and textarea.
      return nullptr;
    }
    if (first_inline->IsButtonOrInputButton()) {
      // Buttons do not accept the first-letter.
      return nullptr;
    }
    if (first_inline->Style().HasPseudoElementStyle(kPseudoIdFirstLetter)) {
      // Applying ::first-letter styles from multiple nested containers is not
      // supported. ::first-letter styles from the inner-most container is
      // applied - bail out.
      return nullptr;
    }
    first_inline = first_inline->SlowFirstChild();
  }
  return nullptr;
}

}  // namespace

LayoutText* FirstLetterPseudoElement::FirstLetterTextLayoutObject(
    const Element& element) {
  LayoutObject* parent_layout_object = nullptr;

  if (element.GetPseudoId() == kPseudoIdFirstLetter) {
    // If the passed-in element is a ::first-letter pseudo-element we need to
    // start from the originating element.
    const Node* const originating_element = element.BoxState().parent.Get();
    parent_layout_object =
        originating_element ? originating_element->GetLayoutObject() : nullptr;
  } else {
    parent_layout_object = element.GetLayoutObject();
  }

  if (!parent_layout_object ||
      !parent_layout_object->Style().HasPseudoElementStyle(
          kPseudoIdFirstLetter) ||
      !CanHaveGeneratedChildren(*parent_layout_object) ||
      !parent_layout_object->CanHaveFirstLineOrLetter()) {
    // This element can not have a styleable ::first-letter.
    return nullptr;
  }

  LayoutObject* inline_child =
      FirstInFlowInlineDescendantForFirstLetter(*parent_layout_object);
  if (!inline_child) {
    return nullptr;
  }

  const LayoutObject* const stay_inside = inline_child->Parent();
  LayoutText* punctuation_text = nullptr;
  LeadingPunctuationState punctuation_state =
      LeadingPunctuationState::kNotStarted;

  while (inline_child) {
    if (inline_child->Style().StyleType() == kPseudoIdFirstLetter) {
      // This can be called when the ::first-letter LayoutObject is already in
      // the tree. We do not want to consider that LayoutObject for our text
      // LayoutObject so we go to the sibling (which is the LayoutTextFragment
      // for the remaining text).
      inline_child = inline_child->NextSibling();
    } else if (inline_child->IsListMarker()) {
      inline_child = inline_child->NextInPreOrderAfterChildren(stay_inside);
    } else if (inline_child->IsInline()) {
      if (auto* const layout_text = DynamicTo<LayoutText>(inline_child)) {
        // Don't apply first letter styling to passwords and other elements
        // obfuscated by -webkit-text-security. Also, see
        // ShouldUpdateLayoutByReattaching() in text.cc.
        if (layout_text->Style().TextSecurity() != ETextSecurity::kNone) {
          return nullptr;
        }
        if (layout_text->IsBR() || layout_text->IsWordBreak()) {
          return nullptr;
        }
        const std::u16string_view str = CompleteTextOf(*layout_text);
        const bool preserve_breaks =
            ShouldPreserveBreaks(inline_child->Style().GetWhiteSpaceCollapse());

        if (FirstLetterLength(str, preserve_breaks, punctuation_state)) {
          // A prefix, or the whole text for the current layout_text is
          // included in the valid ::first-letter text.

          if (punctuation_state == LeadingPunctuationState::kStarted) {
            // So far, we have only seen punctuation. Need to continue looking
            // for a typographic character unit to go along with the
            // punctuation.
            if (!punctuation_text) {
              punctuation_text = layout_text;
            }
          } else {
            // We have found valid ::first-letter text. When the ::first-letter
            // text spans multiple elements, the UA is free to style only one of
            // the elements, all of the elements, or none of the elements. Here
            // we choose to return the first, which matches the Firefox
            // behavior.
            if (punctuation_text) {
              return punctuation_text;
            } else {
              return layout_text;
            }
          }
        } else if (punctuation_state == LeadingPunctuationState::kFinished) {
          // No ::first-letter text seen in this text node. Non-null
          // punctuation_text means we have seen punctuation in a previous text
          // node, but leading_punctuation was reset to false as we encountered
          // spaces or other content that is neither punctuation nor a valid
          // typographic character unit for ::first-letter.
          return nullptr;
        }
      } else if (inline_child->IsAtomicInline() || inline_child->IsMenuList()) {
        return nullptr;
      }
      inline_child = inline_child->NextInPreOrder(stay_inside);
    } else if (inline_child->IsFloatingOrOutOfFlowPositioned()) {
      if (inline_child->Style().StyleType() == kPseudoIdFirstLetter) {
        inline_child = inline_child->SlowFirstChild();
      } else {
        inline_child = inline_child->NextInPreOrderAfterChildren(stay_inside);
      }
    } else {
      return nullptr;
    }
  }
  return nullptr;
}

FirstLetterPseudoElement::FirstLetterPseudoElement(Element& parent)
    : PseudoElement(parent, kPseudoIdFirstLetter) {}

FirstLetterPseudoElement::~FirstLetterPseudoElement() = default;

void FirstLetterPseudoElement::UpdateTextFragments() {
  const std::u16string old_text(remaining_text_layout_object_->CompleteText());

  const bool preserve_breaks = ShouldPreserveBreaks(
      remaining_text_layout_object_->Style().GetWhiteSpaceCollapse());
  LeadingPunctuationState punctuation = LeadingPunctuationState::kNotStarted;
  const uint32_t length =
      FirstLetterLength(old_text, preserve_breaks, punctuation);
  const uint32_t old_length = static_cast<uint32_t>(old_text.size());
  remaining_text_layout_object_->SetTextFragment(old_text.substr(length),
                                                 length, old_length - length);
  remaining_text_layout_object_->SetNeedsCollectInlines();

  for (LayoutObject* child = GetLayoutObject()->SlowFirstChild(); child;
       child = child->NextSibling()) {
    if (!child->IsText() || !To<LayoutText>(child)->IsTextFragment()) {
      continue;
    }
    auto* const child_fragment = To<LayoutTextFragment>(child);
    if (child_fragment->GetFirstLetterPseudoElement() != this) {
      continue;
    }

    child_fragment->SetTextFragment(old_text.substr(0, length), 0, length);
    child_fragment->SetNeedsCollectInlines();

    // Make sure the first-letter layoutObject is set to require a layout as it
    // needs to re-create the line boxes. The remaining text layoutObject
    // will be marked by the LayoutText::setText.
    child_fragment->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    break;
  }
}

void FirstLetterPseudoElement::ClearRemainingTextLayoutObject() {
  DCHECK(remaining_text_layout_object_);
  remaining_text_layout_object_ = nullptr;
  // Blink marks the pseudo-element for a style recalc where this comes out of
  // one, as when a node is removed. Here a removal is seen in an update of
  // the boxes alone, which looks at the originating element's first letter
  // again afterwards.
}

void FirstLetterPseudoElement::DetachLayoutTree() {
  if (remaining_text_layout_object_) {
    if (const Node* const node = remaining_text_layout_object_->GetNode();
        node && node->IsTextNode()) {
      const std::u16string& data = static_cast<const Text*>(node)->Data();
      remaining_text_layout_object_->SetTextFragment(
          data, 0, static_cast<uint32_t>(data.size()));
    }
    remaining_text_layout_object_->SetFirstLetterPseudoElement(nullptr);
    remaining_text_layout_object_->SetIsRemainingTextLayoutObject(false);
  }
  remaining_text_layout_object_ = nullptr;
}

LayoutObject* FirstLetterPseudoElement::CreateLayoutObject(
    const ComputedStyle& style) {
  if (!style.InitialLetter().IsNormal()) [[unlikely]] {
    return bindings::MakeGarbageCollected<LayoutBlockFlow>(this);
  }

  return mitto::CreateLayoutObject(*this, style);
}

scoped_refptr<const ComputedStyle>
FirstLetterPseudoElement::CustomStyleForLayoutObject() {
  LayoutObject* const first_letter_text =
      FirstLetterPseudoElement::FirstLetterTextLayoutObject(*this);
  if (!first_letter_text) {
    return nullptr;
  }
  DCHECK(first_letter_text->Parent());
  auto& originating_element = static_cast<Element&>(*BoxState().parent);
  return GetDocument().GetStyleEngine()->StyleForPseudoElement(
      originating_element, GetPseudoId(),
      first_letter_text->Parent()->FirstLineStyleRef());
}

void FirstLetterPseudoElement::AttachFirstLetterTextLayoutObjects(
    LayoutText* first_letter_text) {
  DCHECK(first_letter_text);

  // The original string is going to be either a generated content string or a
  // DOM node's string. We want the original string before it got transformed in
  // case first-letter has no text-transform or a different text-transform
  // applied to it.
  const std::u16string old_text(CompleteTextOf(*first_letter_text));

  // FIXME: This would already have been calculated in firstLetterLayoutObject.
  // Can we pass the length through?
  const bool preserve_breaks =
      ShouldPreserveBreaks(first_letter_text->Style().GetWhiteSpaceCollapse());
  LeadingPunctuationState punctuation = LeadingPunctuationState::kNotStarted;
  uint32_t length = FirstLetterLength(old_text, preserve_breaks, punctuation);

  const uint32_t old_length = static_cast<uint32_t>(old_text.size());
  // In case of inline level content made of punctuation, we use
  // the whole text length instead of FirstLetterLength.
  if (IsParentInlineLayoutObject(first_letter_text) && length == 0 &&
      old_length) {
    length = old_length;
  }

  const uint32_t remaining_length = old_length - length;

  // Construct a text fragment for the text after the first letter.
  // This text fragment might be empty.
  LayoutTextFragment* remaining_text = nullptr;

  if (first_letter_text->GetNode()) {
    remaining_text = LayoutTextFragment::Create(
        first_letter_text->GetNode(), old_text, length, remaining_length);
  } else {
    remaining_text = LayoutTextFragment::CreateAnonymous(
        GetDocument(), old_text, length, remaining_length);
  }

  remaining_text->SetFirstLetterPseudoElement(this);
  remaining_text->SetIsRemainingTextLayoutObject(true);
  remaining_text->SetStyle(base::WrapRefCounted(&first_letter_text->Style()));

  if (Node* const node = remaining_text->GetNode()) {
    node->BoxState().box = remaining_text;
  }

  remaining_text_layout_object_ = remaining_text;

  LayoutObject* const next_sibling = GetLayoutObject()->NextSibling();
  GetLayoutObject()->Parent()->AddChild(remaining_text, next_sibling);

  // Construct text fragment for the first letter.
  const ComputedStyle* const letter_style = BoxStyle();
  LayoutTextFragment* const letter =
      LayoutTextFragment::CreateAnonymous(GetDocument(), old_text, 0, length);
  letter->SetFirstLetterPseudoElement(this);
  // Blink gives the letter of an initial-letter box another style here, from
  // the font that its paragraph uses, which is not here: the box takes no
  // other size.
  letter->SetStyle(base::WrapRefCounted(letter_style));
  GetLayoutObject()->AddChild(letter);

  first_letter_text->Destroy();
}

}  // namespace mitto
