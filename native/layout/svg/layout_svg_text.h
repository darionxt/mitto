// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_TEXT_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_TEXT_H_

#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_block.h"
#include "mitto/layout/svg/svg_layout_info.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class SVGTextElement;

// The box of a <text>.
class LayoutSVGText final : public LayoutSVGBlock {
 public:
  explicit LayoutSVGText(SVGTextElement* element);

  // The boxes in it are others, or one of them shows another text.
  void SubtreeStructureChanged();
  // This is called whenever a text layout attribute on the <text> or a
  // descendant <tspan> is changed.
  void SetNeedsPositioningValuesUpdate();
  void SetNeedsTextMetricsUpdate();
  bool NeedsTextMetricsUpdate() const { return needs_text_metrics_update_; }

  bool IsObjectBoundingBoxValid() const;
  // Whether its bounds go without the ink of some of its glyphs, as their fonts
  // do not tell it. They hold the glyphs' advances and heights then, which
  // Blink unites with the ink.
  bool LacksInkBounds() const;

  // These two functions return a LayoutSVGText or nullptr: the one that `start`
  // is in, or `start` itself.
  static LayoutSVGText* LocateLayoutSVGTextAncestor(LayoutObject* start);
  static const LayoutSVGText* LocateLayoutSVGTextAncestor(
      const LayoutObject* start);

  static void NotifySubtreeStructureChanged(LayoutObject* object);

  // LayoutObject:
  const char* GetName() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
  void AddChild(LayoutObject* child,
                LayoutObject* before_child = nullptr) override;
  void RemoveChild(LayoutObject* child) override;
  gfx::RectF ObjectBoundingBox() const override;
  gfx::RectF StrokeBoundingBox() const override;
  gfx::RectF DecoratedBoundingBox() const override;
  SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info) override;
  bool RespectsCSSOverflow() const override;
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& accumulated_offset,
                   HitTestPhase phase) override;

  // LayoutBox:
  bool CreatesNewFormattingContext() const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  void UpdateFont();
  void InvalidateDescendantObjectBoundingBoxes();

  // These are mutable for on-demand computation in a const method.
  mutable gfx::RectF bounding_box_;
  mutable bool lacks_ink_bounds_ : 1 = false;
  mutable bool needs_update_bounding_box_ : 1 = true;

  bool needs_text_metrics_update_ : 1 = true;
};

template <>
struct DowncastTraits<LayoutSVGText> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGText();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_TEXT_H_
