// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of the texts of an element of `text-combine-upright: all` in a
// vertical writing mode, as in `<i style="text-combine-upright: all">12</i>`:
// an inline block one em high that lays the texts out across the line, with a
// narrower font or a scale where they would be wider than an em. In a
// horizontal writing mode the texts get none. Its children are texts of Text
// nodes.
//
// Blink's painting of the texts, and their ink, are left out.
//
// Upstream: third_party/blink/renderer/core/layout/layout_text_combine.h
// Upstream: third_party/blink/renderer/core/layout/layout_text_combine.cc

#ifndef MITTO_LAYOUT_LAYOUT_TEXT_COMBINE_H_
#define MITTO_LAYOUT_LAYOUT_TEXT_COMBINE_H_

#include <memory>
#include <optional>
#include <string>

#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace fonts {
class Font;
}

class ComputedStyle;
class LayoutText;

class LayoutTextCombine final : public LayoutBlockFlow {
 public:
  // Not to be called but through CreateAnonymous().
  LayoutTextCombine();
  ~LayoutTextCombine() override;

  const char* GetName() const override;

  // The inline size that the texts fit in: an em, or with no underline or
  // overline an em and a tenth, which Blink gives for EPUB's sake.
  float DesiredWidth() const;
  const std::u16string& GetTextContent() const;

  // The font of a narrower width that the texts fit in, if one does.
  const fonts::Font* CompressedFont() const { return compressed_font_.get(); }
  void SetCompressedFont(std::unique_ptr<const fonts::Font> font);

  // A point or a rect of the texts, as the scale draws them where the texts
  // are scaled, and the other way for a point that hit testing gives.
  PhysicalOffset AdjustOffsetForHitTest(
      const PhysicalOffset& offset_in_container) const;
  PhysicalOffset AdjustOffsetForLocalCaretRect(
      const PhysicalOffset& offset_in_container) const;
  // For LayoutText::PhysicalLinesBoundingBox() and the scrollable overflow of
  // the line box.
  PhysicalRect AdjustRectForBoundingBox(const PhysicalRect& rect) const;

  // Before the texts are laid out again, as InlineNode chooses their font.
  void ResetLayout();
  void SetScaleX(float new_scale_x);
  bool UsesScaleX() const { return scale_x_.has_value(); }

  // What StyleAdjuster::AdjustStyleForTextCombine() makes of the texts' style.
  static void AssertStyleIsValid(const ComputedStyle& style);

  // The wrapper of `text_child`, with the style of an inline block of its own.
  static LayoutTextCombine* CreateAnonymous(LayoutText* text_child);

  // Whether `layout_object` goes in one.
  static bool ShouldBeParentOf(const LayoutObject& layout_object);

  // Whether text in `mode` is combined.
  static bool IsSupportedMode(WritingMode mode) {
    return mode == WritingMode::kVerticalRl || mode == WritingMode::kVerticalLr;
  }

 private:
  PhysicalOffset ApplyScaleX(const PhysicalOffset& offset) const;
  PhysicalRect ApplyScaleX(const PhysicalRect& rect) const;
  PhysicalSize ApplyScaleX(const PhysicalSize& size) const;
  PhysicalOffset UnapplyScaleX(const PhysicalOffset& offset) const;

  float ComputeInlineSpacing() const;

  // The scale that makes the texts an em wide, where no narrower font fits.
  // With it the texts take the style's font, and not `compressed_font_`.
  std::optional<float> scale_x_;

  // The style's font in a narrower width.
  std::unique_ptr<const fonts::Font> compressed_font_;
};

template <>
struct DowncastTraits<LayoutTextCombine> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutTextCombine();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_TEXT_COMBINE_H_
