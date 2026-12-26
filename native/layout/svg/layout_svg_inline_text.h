// Copyright (C) 2006 Oliver Hunt <ojh16@student.canterbury.ac.nz>
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2006 Apple Computer Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline_text.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline_text.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_INLINE_TEXT_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_INLINE_TEXT_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/style_font.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class Node;

// The box of a text node in SVG. The lines measure it by a font of the size
// that it has on the screen, and divide what they measure by the factor.
class LayoutSVGInlineText final : public LayoutText {
 public:
  LayoutSVGInlineText(Node* node, std::u16string text);
  ~LayoutSVGInlineText() override;

  float ScalingFactor() const { return scaling_factor_; }
  // Once it has a style.
  const StyleFont& ScaledFont() const { return *scaled_font_; }
  void UpdateScaledFont();
  static float ComputeFontScale(const LayoutObject& object);
  // The font of the size that the style of `object` has on the screen, and in
  // `scaling_factor` how much larger that is.
  static scoped_refptr<const StyleFont> ComputeNewScaledFontForStyle(
      const LayoutObject& object,
      float& scaling_factor);

  // LayoutObject:
  const char* GetName() const override;
  void InvalidateLayoutForFontUpdates() override;
  gfx::RectF ObjectBoundingBox() const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  bool IsFontFallbackValid() const override;
  // LayoutText:
  void TextDidChange() override;

 private:
  float scaling_factor_ = 1;
  scoped_refptr<const StyleFont> scaled_font_;
};

template <>
struct DowncastTraits<LayoutSVGInlineText> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGInlineText();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_INLINE_TEXT_H_
