// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004-2009, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// A text in the box tree. It has the style of the box that it is in, and no
// width or height of its own: the lines of a block hold pieces of it, after
// `text-transform` and `-webkit-text-security` have changed it.
//
// Upstream: third_party/blink/renderer/core/layout/layout_text.h
// Upstream: third_party/blink/renderer/core/layout/layout_text.cc

#ifndef MITTO_LAYOUT_LAYOUT_TEXT_H_
#define MITTO_LAYOUT_LAYOUT_TEXT_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>

#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_object.h"
#include "mitto/text/text_offset_map.h"
#include "third_party/icu/source/common/unicode/umachine.h"

namespace mitto {

class OffsetMapping;
enum class SymbolMarker : uint8_t;

class LayoutText : public LayoutObject {
 public:
  LayoutText(Node* node, std::u16string text);
  ~LayoutText() override;

  static LayoutText* CreateAnonymous(Document& document,
                                     scoped_refptr<const ComputedStyle> style,
                                     std::u16string text);

  const char* GetName() const override;

  // Whether it is a part of its node's text, as `::first-letter` cuts it.
  bool IsTextFragment() const { return HasType(kTextFragment); }

  // The text as the node has it, and as the lines show it.
  const std::u16string& OriginalText() const { return original_text_; }
  const std::u16string& TransformedText() const {
    return transformed_ ? transformed_->text : original_text_;
  }
  bool HasEmptyText() const { return TransformedText().empty(); }
  // What the lines show of its node's text, with white space collapsed: of the
  // first letter too, where that is in the same lines as the rest. Empty for a
  // text that has no node or is not laid out.
  std::u16string PlainText() const;
  // The part that `::first-letter` styles, for the rest of such a text. Null
  // for any other.
  virtual const LayoutText* GetFirstLetterPart() const;
  // Takes the node's new data.
  void SetText(std::u16string text);
  // What a ::marker or a counter() shows in place of the text's characters, or
  // kNone for the characters.
  SymbolMarker Symbol() const { return symbol_; }
  void SetSymbol(SymbolMarker symbol);
  // Where its text starts in that of its node: after the first letter, for
  // the rest of a text that `::first-letter` styles.
  virtual uint32_t TextStartOffset() const;

  // Where a caret may stand in it. The offsets are those of the original text,
  // from its start on, and answer for the lines as the last layout made them.
  //
  // The first and the last place: before the first character that the lines
  // show and after the last, or 0 and the length if they show none.
  uint32_t CaretMinOffset() const;
  uint32_t CaretMaxOffset() const;
  // Whether a caret may stand at `offset`, next to a character that the lines
  // show, but not after a line break.
  bool ContainsCaretOffset(uint32_t offset) const;
  // Whether the lines show the character right after or right before `offset`.
  bool IsBeforeNonCollapsedCharacter(uint32_t offset) const;
  bool IsAfterNonCollapsedCharacter(uint32_t offset) const;
  // Whether the lines show any of its characters.
  bool HasNonCollapsedText() const;

  // Whether the text is empty or white space that its style collapses.
  bool IsAllCollapsibleWhitespace() const;

  // Which character of the transformed text stands for which of the original
  // one, or null where each stands for the one at its own place.
  const text::TextOffsetMap* GetTextOffsetMap() const {
    return transformed_ && !transformed_->offset_map.IsEmpty()
               ? &transformed_->offset_map
               : nullptr;
  }

  // Transforms the text again, as `text-transform: capitalize` looks at the
  // character before it, which is another one now.
  void PreviousTextMayHaveChanged();

  // Loads the font that its style gives it, unless that was done since the
  // style changed. BoxTree calls this where styles go by layout.
  void LoadFont();

  // The fragment items of the lines that hold it.
  bool HasInlineFragments() const final;
  uint32_t FirstInlineFragmentItemIndex() const final;
  void ClearFirstInlineFragmentItemIndex() final;
  void SetFirstInlineFragmentItemIndex(uint32_t) final;

  // The union of the rects of its fragment items, in the fragment of the block
  // that holds its lines.
  PhysicalRect PhysicalLinesBoundingBox() const;
  PhysicalOffset FirstLineBoxTopLeft() const;

  enum ClippingOption { kNoClipping, kClipToEllipsis };

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

  // Takes `text` and transforms it, as SetText() does, but tells no one.
  void SetTextInternal(std::u16string text);
  // Tells layout that the text is another. A part of a text takes the whole of
  // the new one.
  virtual void TextDidChange();

  // The last character of the text before this one in the same block, or a
  // space if none is.
  virtual UChar32 PreviousCharacter() const;

  // The node whose content its text is or is a part of, or null for generated
  // text.
  virtual const Node* NodeOfText() const;

 private:
  struct Transformed {
    std::u16string text;
    // Empty if no change of the text changed its length.
    text::TextOffsetMap offset_map;
  };

  void UpdateTransformedText();

  // The mapping of its lines if they show a text of a node, or null.
  const OffsetMapping* MappingOfNodeText() const;
  // CaretOffsetForPosition() of an offset in the node's content, or none for
  // one that is not in this text.
  std::optional<uint32_t> CaretOffsetForNodeOffset(
      std::optional<uint32_t> node_offset) const;

  // PhysicalRectCollector should be like a function:
  // void (const PhysicalRect&).
  template <typename PhysicalRectCollector>
  void CollectLineBoxRects(const PhysicalRectCollector&,
                           ClippingOption option = kNoClipping) const;

  std::u16string original_text_;
  // Null if it is the original one.
  std::unique_ptr<const Transformed> transformed_;
  uint32_t first_fragment_item_index_ = 0u;
  // Whether LoadFont() is still to come for its style.
  bool needs_font_ = false;
  SymbolMarker symbol_{};
};

template <>
struct DowncastTraits<LayoutText> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsText(); }
};

// The line break of a <br>.
class LayoutBR final : public LayoutText {
 public:
  explicit LayoutBR(Node* node);

  const char* GetName() const override;
};

// The place of a <wbr>, where a line may end.
class LayoutWordBreak final : public LayoutText {
 public:
  explicit LayoutWordBreak(Node* node);

  const char* GetName() const override;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_TEXT_H_
