// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_text_combine.h"

#include <memory>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/style_adjuster.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/style_font.h"

namespace mitto {

namespace {

float OneEm(const ComputedStyle& style) {
  return style.GetFont()->GetFont().description().computed_size;
}

}  // namespace

LayoutTextCombine::LayoutTextCombine() : LayoutBlockFlow(nullptr) {
  AddType(kTextCombine);
}

LayoutTextCombine::~LayoutTextCombine() = default;

const char* LayoutTextCombine::GetName() const {
  return "LayoutTextCombine";
}

// static
LayoutTextCombine* LayoutTextCombine::CreateAnonymous(LayoutText* text_child) {
  DCHECK(ShouldBeParentOf(*text_child)) << text_child;
  auto* const layout_object =
      bindings::MakeGarbageCollected<LayoutTextCombine>();
  layout_object->SetDocumentForAnonymous(text_child->GetDocument());
  ComputedStyleBuilder builder(
      *CreateAnonymousStyle(text_child->Style(), EDisplay::kInlineBlock));
  AdjustStyleForTextCombine(builder);
  layout_object->SetStyle(builder.BuildStyle());
  // Blink's AddChild() does this for every text that goes in the box.
  text_child->SetStyle(base::WrapRefCounted(&layout_object->Style()));
  layout_object->AddChild(text_child);
  AssertStyleIsValid(text_child->Style());
  return layout_object;
}

// static
bool LayoutTextCombine::ShouldBeParentOf(const LayoutObject& layout_object) {
  if (!IsSupportedMode(layout_object.Style().GetWritingMode()) ||
      !layout_object.IsText()) [[likely]] {
    return false;
  }
  return layout_object.Style().HasTextCombine();
}

const std::u16string& LayoutTextCombine::GetTextContent() const {
  DCHECK(!NeedsCollectInlines() && GetInlineNodeData()) << this;
  return GetInlineNodeData()->text_content;
}

// static
void LayoutTextCombine::AssertStyleIsValid(const ComputedStyle& style) {
  // See also AdjustStyleForTextCombine().
#if DCHECK_IS_ON()
  DCHECK_EQ(style.GetTextDecorationLine(), TextDecorationLine::kNone);
  DCHECK_EQ(style.GetTextEmphasisMark(), TextEmphasisMark::kNone);
  DCHECK_EQ(style.GetWritingMode(), WritingMode::kHorizontalTb);
  DCHECK_EQ(style.GetFont()->GetFont().description().letter_spacing, 0.0f);
  DCHECK(!style.HasAppliedTextDecorations());
  DCHECK(style.TextIndent() == Length::Fixed());
  DCHECK_EQ(style.GetFont()->GetFont().description().orientation,
            fonts::FontOrientation::kHorizontal);
#endif
}

float LayoutTextCombine::DesiredWidth() const {
  DCHECK_EQ(Style().GetFont()->GetFont().description().orientation,
            fonts::FontOrientation::kHorizontal);
  const float one_em = OneEm(Style());
  const TextDecorationLine decorations =
      Parent()->Style().TextDecorationsInEffect();
  if ((decorations &
       (TextDecorationLine::kUnderline | TextDecorationLine::kOverline)) !=
      TextDecorationLine::kNone) {
    return one_em;
  }
  // An em and a tenth with no underline and no overline, which looks better.
  // The specification does not have it, but the EPUB group wants it.
  // https://www.w3.org/TR/css-writing-modes-3/
  constexpr float kTextCombineMargin = 1.1f;
  return one_em * kTextCombineMargin;
}

float LayoutTextCombine::ComputeInlineSpacing() const {
  DCHECK_EQ(Style().GetFont()->GetFont().description().orientation,
            fonts::FontOrientation::kHorizontal);
  DCHECK(scale_x_);
  const LayoutUnit line_height = Style().GetFontHeight().LineHeight();
  return (line_height - DesiredWidth()) / 2;
}

PhysicalOffset LayoutTextCombine::ApplyScaleX(
    const PhysicalOffset& offset) const {
  DCHECK(scale_x_.has_value());
  const float spacing = ComputeInlineSpacing();
  return PhysicalOffset(LayoutUnit(offset.left * *scale_x_ + spacing),
                        offset.top);
}

PhysicalRect LayoutTextCombine::ApplyScaleX(const PhysicalRect& rect) const {
  DCHECK(scale_x_.has_value());
  return PhysicalRect(ApplyScaleX(rect.offset), ApplyScaleX(rect.size));
}

PhysicalSize LayoutTextCombine::ApplyScaleX(const PhysicalSize& size) const {
  DCHECK(scale_x_.has_value());
  return PhysicalSize(LayoutUnit(size.width * *scale_x_), size.height);
}

PhysicalOffset LayoutTextCombine::UnapplyScaleX(
    const PhysicalOffset& offset) const {
  DCHECK(scale_x_.has_value());
  const float spacing = ComputeInlineSpacing();
  return PhysicalOffset(LayoutUnit((offset.left - spacing) / *scale_x_),
                        offset.top);
}

PhysicalOffset LayoutTextCombine::AdjustOffsetForHitTest(
    const PhysicalOffset& offset_in_container) const {
  if (!scale_x_) {
    return offset_in_container;
  }
  return UnapplyScaleX(offset_in_container);
}

PhysicalOffset LayoutTextCombine::AdjustOffsetForLocalCaretRect(
    const PhysicalOffset& offset_in_container) const {
  if (!scale_x_) {
    return offset_in_container;
  }
  return ApplyScaleX(offset_in_container);
}

PhysicalRect LayoutTextCombine::AdjustRectForBoundingBox(
    const PhysicalRect& rect) const {
  if (!scale_x_) {
    return rect;
  }
  // See "text-combine-upright-compression-007.html".
  return ApplyScaleX(rect);
}

void LayoutTextCombine::ResetLayout() {
  compressed_font_.reset();
  scale_x_.reset();
}

void LayoutTextCombine::SetScaleX(float new_scale_x) {
  DCHECK_GT(new_scale_x, 0.0f);
  DCHECK(!scale_x_.has_value());
  DCHECK(!compressed_font_);
  // Blink notes that even a rounded scale, as LayoutUnit::FromFloatRound()
  // gives, leaves gaps between the painted characters in
  // text-combine-upright-value-all-002.html.
  scale_x_ = new_scale_x;
}

void LayoutTextCombine::SetCompressedFont(
    std::unique_ptr<const fonts::Font> font) {
  DCHECK(!compressed_font_);
  DCHECK(!scale_x_.has_value());
  compressed_font_ = std::move(font);
}

}  // namespace mitto
