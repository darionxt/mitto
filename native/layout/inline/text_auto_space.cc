// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/text_auto_space.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "mitto/fonts/character.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "mitto/text/text_direction.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

using fonts::EastAsianSpacingType;
using fonts::OffsetWithSpacing;

bool IsMacrolanguageChinese(const InlineNode& node) {
  const std::optional<fonts::LayoutLocale>& locale =
      node.Style().GetFont()->GetFont().description().locale;
  return locale && locale->IsMacrolanguageChinese();
}

// Resolve UTR#59: East Asian Spacing "Conditional".
// https://unicode.org/reports/tr59/
inline EastAsianSpacingType ResolveConditional(EastAsianSpacingType& type,
                                               bool is_chinese) {
  if (type != EastAsianSpacingType::kConditional) {
    return type;
  }
  return is_chinese ? EastAsianSpacingType::kNarrow
                    : EastAsianSpacingType::kOther;
}

// Whether the font's orientation is `kVerticalUpright`, as Blink's
// ComputeFontOrientation() makes it of the writing mode and `text-orientation`.
// The font's description does not have it here.
bool IsVerticalUpright(const ComputedStyle& style) {
  const WritingMode mode = style.GetWritingMode();
  return (mode == WritingMode::kVerticalRl ||
          mode == WritingMode::kVerticalLr) &&
         style.GetTextOrientation() == ETextOrientation::kUpright;
}

bool IsRubyColumnItem(const InlineItem& item) {
  return item.Type() == InlineItem::kOpenRubyColumn ||
         item.Type() == InlineItem::kCloseRubyColumn ||
         item.Type() == InlineItem::kRubyLinePlaceholder;
}

// Returns a copy of `text` where characters belonging to ruby annotations are
// replaced with a combining mark. The autospace loop skips Gc=Mark characters,
// so masked ruby annotation text is excluded from spacing decisions.
constexpr char16_t kRubyAnnotationMaskCharacter =
    0x0300;  // COMBINING GRAVE ACCENT

std::u16string MaskRubyAnnotations(std::u16string_view text,
                                   const InlineItems& items) {
  std::u16string buffer(text);
  unsigned ruby_text_nesting_level = 0;
  for (size_t index = 0; index < items.size(); ++index) {
    const InlineItem& item = *items[index];
    const bool is_ruby_annotation =
        ruby_text_nesting_level || IsRubyColumnItem(item);
    if (is_ruby_annotation) {
      for (uint32_t i = item.StartOffset(); i < item.EndOffset(); ++i) {
        buffer[i] = kRubyAnnotationMaskCharacter;
      }
    }
    if (item.Type() == InlineItem::kOpenTag ||
        item.Type() == InlineItem::kCloseTag) {
      const LayoutObject* object = item.GetLayoutObject();
      if (object && object->IsInlineRubyText()) {
        if (item.Type() == InlineItem::kOpenTag) {
          ++ruby_text_nesting_level;
        } else {
          DCHECK_GT(ruby_text_nesting_level, 0u);
          --ruby_text_nesting_level;
        }
      }
    }
  }
  return buffer;
}

//
// This class keeps track of the `InlineItem` in sync with the text offset, in
// order to apply the East Asian Spacing as defined by the [UTR#59].
//
// The spacing is determined for each `InlineItem`. When the text offset
// advances to the next `InlineItem`, this class finalizes the spacings for the
// `InlineItem` and applies them.
//
// [UTR#59]: https://unicode.org/reports/tr59/
//
class SpacingApplier {
  CPPGC_STACK_ALLOCATED();

 public:
  SpacingApplier(uint32_t offset,
                 InlineItems& items,
                 TextAutoSpace::Callback* callback,
                 bool ignore_ruby_annotation)
      : ignore_ruby_annotation_(ignore_ruby_annotation),
        items_(items),
        callback_for_testing_(callback) {
    item_ = (*items_)[0];
    DidChangeItem();
    if (ignore_ruby_annotation_) {
      // Skip zero-length items (e.g. ruby column markers) and stop on the text
      // item that owns `offset`.
      while ((offset > item_end_offset_ || !item_->Length() ||
              (offset == item_end_offset_ &&
               item_->Type() != InlineItem::kText)) &&
             item_index_ + 1 != items_->size()) {
        AdvanceItem();
      }
    } else {
      while (offset > item_end_offset_) {
        AdvanceItem();
      }
    }
    if (!is_disabled_ && !IsOffsetDisabled(offset)) {
      InsertSpaceBefore(offset);
    }
  }

  uint32_t ItemEndOffset() const { return item_end_offset_; }
  bool IsDisabled() const { return is_disabled_; }
  bool IsOffsetDisabled(uint32_t offset) const {
    return is_last_disabled_ && offset == item_->StartOffset();
  }

  void InsertSpaceBefore(uint32_t offset) {
    DCHECK(item_);
    DCHECK_GE(offset, item_->StartOffset());
    DCHECK(!(is_disabled_ && offset < item_end_offset_));
    DCHECK(!IsOffsetDisabled(offset));

    // If the `offset` is for `item_`, buffer the `offset` and done.
    if (offset < item_end_offset_) {
      offsets_with_spacing_.push_back(OffsetWithSpacing{offset, 0});
      return;
    }

    // If the `offset` is at the boundary, add to the earlier item if it's LTR.
    const bool is_offset_for_last_item =
        offset == item_end_offset_ && IsLtr(item_->Direction());

    // Advance the item before applying because the next item may affect the
    // spacing.
    InlineItem* last_item = item_;
    const ComputedStyle* last_style = style_;
    while (offset >= item_end_offset_) {
      AdvanceItem();
    }
    if (is_disabled_ || IsOffsetDisabled(offset)) [[unlikely]] {
      ApplyIfNeeded(last_style, last_item);
    } else if (is_offset_for_last_item) {
      offsets_with_spacing_.push_back(OffsetWithSpacing{offset, 0});
      Apply(*last_style, *last_item);
    } else {
      ApplyIfNeeded(last_style, last_item);
      offsets_with_spacing_.push_back(OffsetWithSpacing{offset, 0});
    }
  }

  void ApplyIfNeeded() { ApplyIfNeeded(style_, item_); }

  void ApplyIfNeeded(const ComputedStyle* style, InlineItem* item) {
    if (!offsets_with_spacing_.empty()) [[unlikely]] {
      Apply(*style, *item);
    }
  }

  void Apply(const ComputedStyle& style, InlineItem& item) {
    const float spacing =
        style.GetFont()->GetFont().PrimaryFont().TextAutoSpaceInlineSize();
    for (OffsetWithSpacing& offset_with_spacing : offsets_with_spacing_) {
      offset_with_spacing.spacing = spacing;
    }

    // Blink also marks the item's result as one that a layout after a change
    // does not take over, which no layout here does.
    DCHECK(item.TextShapeResult());
    fonts::ShapeResult shape_result = item.TextShapeResult()->data;
    shape_result.ApplyTextAutoSpacing(offsets_with_spacing_);
    item.SetShapeResult(
        base::MakeRefCounted<base::RefCountedData<fonts::ShapeResult>>(
            std::move(shape_result)));
    if (callback_for_testing_) [[unlikely]] {
      callback_for_testing_->DidApply(offsets_with_spacing_);
    }
    offsets_with_spacing_.clear();
  }

 private:
  void AdvanceItem() {
    is_last_disabled_ = is_disabled_;
    ++item_index_;
    CHECK_LT(item_index_, items_->size());
    item_ = (*items_)[item_index_];
    DidChangeItem();
  }

  void DidChangeItem() {
    item_end_offset_ = item_->EndOffset();
    if (ignore_ruby_annotation_ && IsRubyColumnItem(*item_)) [[unlikely]] {
      is_disabled_ = false;
      return;
    }
    if (!item_->Length()) [[unlikely]] {
      if (ignore_ruby_annotation_) {
        is_disabled_ = false;
      }
      return;
    }
    if (!item_->GetLayoutObject()) [[unlikely]] {
      is_disabled_ = true;
      return;
    }
    const ComputedStyle* style = &item_->Style();
    if (style != style_) {
      style_ = style;
      is_disabled_by_style_ =
          style->TextAutospace() != ETextAutospace::kNormal ||
          // Upright non-ideographic characters are `kOther`.
          // https://drafts.csswg.org/css-text-4/#non-ideographic-letters
          IsVerticalUpright(*style);
    }
    is_disabled_ = is_disabled_by_style_ || !item_->TextShapeResult();
  }

  uint32_t item_end_offset_ = 0;
  bool is_disabled_ = false;
  bool is_disabled_by_style_ = false;
  bool is_last_disabled_ = false;
  const bool ignore_ruby_annotation_ = false;
  const raw_ref<InlineItems> items_;
  size_t item_index_ = 0;
  raw_ptr<InlineItem> item_ = nullptr;
  raw_ptr<const ComputedStyle> style_ = nullptr;
  std::vector<OffsetWithSpacing> offsets_with_spacing_;
  raw_ptr<TextAutoSpace::Callback> callback_for_testing_ = nullptr;
};

}  // namespace

TextAutoSpace::TextAutoSpace(const InlineItemsData& data) {
  if (data.text_content_is_8bit) {
    return;
  }
  bool has_autospace_text = false;
  for (size_t index = 0; index < data.items.size(); ++index) {
    const InlineItem& item = *data.items[index];
    if (item.Type() == InlineItem::kText &&
        item.Style().TextAutospace() != ETextAutospace::kNoAutospace) {
      has_autospace_text = true;
      break;
    }
  }
  if (!has_autospace_text ||
      std::ranges::none_of(data.text_content, [](char16_t ch) {
        return fonts::MayNeedEastAsianSpacing(ch);
      })) {
    return;
  }

  may_apply_ = true;
}

void TextAutoSpace::Apply(const InlineNode& node,
                          InlineItemsData& data,
                          bool has_ruby) {
  const std::u16string& text = data.text_content;
  DCHECK(!data.text_content_is_8bit);
  DCHECK_EQ(text.size(), data.items.back()->EndOffset());
  DCHECK(MayApply());

  EastAsianSpacingType last_type = EastAsianSpacingType::kOther;
  bool is_last_wide = false;
  std::optional<SpacingApplier> applier_opt;
  std::optional<bool> is_chinese;

  // Blink's TextAutoSpaceIgnoreRubyAnnotation is on for stable.
  const bool ignore_ruby_annotation = has_ruby;
  const std::u16string masked_text = ignore_ruby_annotation
                                         ? MaskRubyAnnotations(text, data.items)
                                         : std::u16string();
  const std::u16string_view iter_text =
      ignore_ruby_annotation ? masked_text : text;
  size_t offset = 0;
  while (offset < iter_text.size()) {
    size_t next_offset = offset;
    UChar32 ch;
    U16_NEXT(iter_text, next_offset, iter_text.size(), ch);
    if (fonts::IsGcMark(ch)) [[unlikely]] {
      offset = next_offset;
      continue;
    }
    EastAsianSpacingType type = fonts::GetEastAsianSpacingType(ch);
    const bool is_wide = type == EastAsianSpacingType::kWide;
    if (is_wide || is_last_wide) [[unlikely]] {
      // Resolve `kConditional` to `kNarrow` or `kOther`.
      if (!is_chinese) [[unlikely]] {
        is_chinese = IsMacrolanguageChinese(node);
      }
      type = ResolveConditional(type, *is_chinese);
      last_type = ResolveConditional(last_type, *is_chinese);

      const bool needs_space =
          (is_last_wide && type == EastAsianSpacingType::kNarrow) ||
          (is_wide && last_type == EastAsianSpacingType::kNarrow);
      if (needs_space) [[unlikely]] {
        const uint32_t space_offset = static_cast<uint32_t>(offset);
        if (!applier_opt) {
          applier_opt.emplace(space_offset, data.items, callback_for_testing_,
                              ignore_ruby_annotation);
        } else {
          applier_opt->InsertSpaceBefore(space_offset);
        }

        SpacingApplier& applier = *applier_opt;
        if (applier.IsDisabled()) [[unlikely]] {
          const uint32_t item_end_offset = applier.ItemEndOffset();
          DCHECK_GE(item_end_offset, space_offset);
          offset = item_end_offset;
          last_type = EastAsianSpacingType::kOther;
          is_last_wide = false;
          continue;
        }
      }
    }
    last_type = type;
    is_last_wide = is_wide;
    offset = next_offset;
  }

  // Apply the pending spacing for the last item if needed.
  if (applier_opt) {
    applier_opt->ApplyIfNeeded();
  }
}

}  // namespace mitto
