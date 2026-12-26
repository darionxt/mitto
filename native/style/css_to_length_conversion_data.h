// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What a value's relative lengths resolve against while a style is made: the
// fonts and lines of the element and the root, the viewport, and what only the
// element knows.
//
// Upstream: third_party/blink/renderer/core/css/css_to_length_conversion_data.h
// Upstream: third_party/blink/renderer/core/css/css_to_length_conversion_data.cc

#ifndef MITTO_STYLE_CSS_TO_LENGTH_CONVERSION_DATA_H_
#define MITTO_STYLE_CSS_TO_LENGTH_CONVERSION_DATA_H_

#include <stdint.h>

#include <optional>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/font_size_style.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_tree_id.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {

class AnchorEvaluator;
class ComputedStyle;
class ComputedStyleGetters;
class Node;

class CssToLengthConversionData final : public CssLengthResolver {
 public:
  // What the conversions depended on, so that only the styles that have it are
  // made again when it changes.
  using Flags = uint32_t;
  enum Flag : Flags {
    // em
    kEm = 1u << 0,
    // rem, and every other unit of the root's
    kRootFontRelative = 1u << 1,
    // ex, ch, ic, cap, lh, and the root's
    kGlyphRelative = 1u << 2,
    // v*
    kViewport = 1u << 3,
    // sv*, lv*
    kSmallLargeViewport = 1u << 4,
    // dv*
    kDynamicViewport = 1u << 5,
    // cq*
    kContainerRelative = 1u << 6,
    // A name that means what its tree of nodes has by it.
    kTreeScopedReference = 1u << 7,
    // vi, vb, cqi, cqb and the like
    kLogicalDirectionRelative = 1u << 8,
    // anchor(), anchor-size()
    kAnchorRelative = 1u << 9,
    kCapRelative = 1u << 10,
    kRcapRelative = 1u << 11,
    kIcRelative = 1u << 12,
    kRicRelative = 1u << 13,
    kLhRelative = 1u << 14,
    kRlhRelative = 1u << 15,
    kChRelative = 1u << 16,
    kRchRelative = 1u << 17,
    kRexRelative = 1u << 18,
    // sibling-index(), sibling-count()
    kSiblingRelative = 1u << 19,
    // random() with a value of its own for each element
    kElementDependentRandom = 1u << 20,
    // anchor(), anchor-size() of the default anchor
    kDefaultAnchorRelative = 1u << 21,
  };

  // The fonts and lines that units go by: the element's or, for lh, those that
  // its line-height inherits, and the root's.
  struct FontSizes {
    // The units of the root are the element's where there is no root style, as
    // on the root itself. Units of glyphs need fonts with a cache, which
    // StyleFont::Initial() is without.
    FontSizes(const FontSizeStyle& style, const ComputedStyle* root_style);
    FontSizes(const FontSizeStyle& style, const FontSizeStyle& root_style);
    FontSizes(const FontSizes&);
    FontSizes& operator=(const FontSizes&);
    ~FontSizes();

    FontSizeStyle style;
    FontSizeStyle root_style;
  };

  // In CSS pixels.
  struct ViewportSize {
    ViewportSize() = default;
    ViewportSize(double width, double height)
        : large_width(width),
          large_height(height),
          small_width(width),
          small_height(height),
          dynamic_width(width),
          dynamic_height(height) {}

    bool operator==(const ViewportSize& other) const = default;

    void Subtract(const gfx::Size& scrollbars);

    // v*, lv*
    double large_width = 0;
    double large_height = 0;
    double small_width = 0;
    double small_height = 0;
    double dynamic_width = 0;
    double dynamic_height = 0;
  };

  // What only the element that the value is for can tell.
  class ElementContext {
   public:
    // In CSS pixels, or nullopt if no container around the element has a size
    // in the direction.
    virtual std::optional<double> ContainerWidth() const = 0;
    virtual std::optional<double> ContainerHeight() const = 0;
    // 1 for a value from the sheet of a tree that the element's own is in.
    // `value_tree` is that of the sheet, or null for a value from none.
    virtual double SiblingIndex(const Node* value_tree) const = 0;
    virtual double SiblingCount(const Node* value_tree) const = 0;
    // Null for null.
    virtual StyleTreeId TreeIdOf(const Node* value_tree) const = 0;
    // The same each time that a key is asked for, from 0 up to 1.
    virtual double RandomBaseValue(const CssRandomKey& key) const = 0;

   protected:
    ~ElementContext() = default;
  };

  // What anchor() and anchor-size() go by while layout places the box.
  struct AnchorData {
    AnchorData(AnchorEvaluator& evaluator,
               DefaultAnchorData default_anchor,
               const std::optional<PositionAreaOffsets>& area);
    AnchorData(const AnchorData&);
    AnchorData& operator=(const AnchorData&);
    ~AnchorData();

    // Outlives this.
    raw_ptr<AnchorEvaluator> evaluator;
    DefaultAnchorData default_anchor;
    std::optional<PositionAreaOffsets> area;
  };

  // `flags`, and `element` if there is one, outlive this. A `zoom` of 0 is the
  // least that there is.
  CssToLengthConversionData(WritingMode writing_mode,
                            const FontSizes& font_sizes,
                            const FontSizes& line_heights,
                            const ViewportSize& viewport_size,
                            float zoom,
                            Flags& flags,
                            const ElementContext* element);
  // For a value of `element_style`, whose own line-height lh cannot go by.
  CssToLengthConversionData(const ComputedStyleGetters& element_style,
                            const ComputedStyle* parent_style,
                            const ComputedStyle* root_style,
                            const ViewportSize& viewport_size,
                            float zoom,
                            Flags& flags,
                            const ElementContext* element);
  CssToLengthConversionData(const CssToLengthConversionData&);
  CssToLengthConversionData& operator=(const CssToLengthConversionData&);
  ~CssToLengthConversionData() override;

  void SetFontSizes(const FontSizes& font_sizes) { font_sizes_ = font_sizes; }
  void SetLineHeights(const FontSizes& line_heights) {
    line_heights_ = line_heights;
  }

  void SetAnchorData(AnchorData data);
  // The tree of the sheet that the values to convert are from, as Blink's
  // values with a tree scope hold it themselves. Null for none.
  void SetValueTree(const Node* tree) { value_tree_ = tree; }

  CssToLengthConversionData CopyWithAdjustedZoom(float new_zoom) const;
  CssToLengthConversionData Unzoomed() const { return CopyWithAdjustedZoom(1); }

  // Says that the value depends on `flag`, for what no unit says it of.
  void SetFlag(Flag flag) const { *flags_ |= flag; }

  std::optional<double> SiblingIndex() const override;
  std::optional<double> SiblingCount() const override;
  std::optional<double> RandomBaseValue(const CssRandomKey& key) const override;
  std::optional<double> EvaluateAnchor(const CssAnchorQuery& query,
                                       float percentage) const override;

 private:
  double FontRelativeSize(CssUnit unit) const override;
  double ViewportWidth(Viewport viewport) const override;
  double ViewportHeight(Viewport viewport) const override;
  double ContainerWidth() const override;
  double ContainerHeight() const override;
  bool IsHorizontalWritingMode() const override;

  WritingMode writing_mode_;
  FontSizes font_sizes_;
  FontSizes line_heights_;
  ViewportSize viewport_size_;
  raw_ptr<Flags> flags_;
  raw_ptr<const ElementContext> element_;
  std::optional<AnchorData> anchor_data_;
  // RAW_PTR_EXCLUSION: cppgc's, which the element that the values are for keeps
  // alive.
  RAW_PTR_EXCLUSION const Node* value_tree_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_TO_LENGTH_CONVERSION_DATA_H_
