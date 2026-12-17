// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How far a line or a box in it reaches above and below the baseline.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_height.h
// Upstream: third_party/blink/renderer/platform/fonts/font_height.cc

#ifndef MITTO_FONTS_FONT_HEIGHT_H_
#define MITTO_FONTS_FONT_HEIGHT_H_

#include <algorithm>

#include "base/check.h"
#include "mitto/geometry/layout_unit.h"

namespace mitto {

// Represents line-progression metrics for line boxes and inline boxes.
// Computed for inline boxes, then the metrics of inline boxes are united to
// compute metrics for line boxes.
// https://drafts.csswg.org/css2/visudet.html#line-height
struct FontHeight {
  FontHeight() = default;
  FontHeight(LayoutUnit ascent, LayoutUnit descent)
      : ascent(ascent), descent(descent) {}

  // "Empty" is for when zero is a valid non-empty value.
  static FontHeight Empty() {
    return FontHeight(LayoutUnit::Min(), LayoutUnit::Min());
  }
  bool IsEmpty() const {
    return ascent == LayoutUnit::Min() && descent == LayoutUnit::Min();
  }

  LayoutUnit LineHeight() const { return ascent + descent; }

  bool operator==(const FontHeight& other) const {
    return ascent == other.ascent && descent == other.descent;
  }

  // True if `other`'s ascent and descent are both equal to or less than `this`.
  bool Contains(const FontHeight& other) const {
    return other.ascent <= ascent && other.descent <= descent;
  }

  // Add the leading space. `leading_space.ascent` will be added into ascent and
  // `leading_space.descent` will be added to descent.
  // https://drafts.csswg.org/css2/visudet.html#leading
  void AddLeading(const FontHeight& leading_space) {
    DCHECK(!IsEmpty());
    ascent += leading_space.ascent;
    descent += leading_space.descent;
  }

  // Move the metrics by the specified amount, in line progression direction.
  void Move(LayoutUnit delta) {
    DCHECK(!IsEmpty());
    ascent -= delta;
    descent += delta;
  }

  // Unite a metrics for an inline box to a metrics for a line box.
  void Unite(const FontHeight& other) {
    ascent = std::max(ascent, other.ascent);
    descent = std::max(descent, other.descent);
  }

  void operator+=(const FontHeight& other) {
    DCHECK(ascent != LayoutUnit::Min() && descent != LayoutUnit::Min());
    DCHECK(other.ascent != LayoutUnit::Min() &&
           other.descent != LayoutUnit::Min());
    ascent += other.ascent;
    descent += other.descent;
  }

  // Ascent and descent of glyphs, or synthesized for replaced elements.
  // Then united to compute 'text-top' and 'text-bottom' of line boxes.
  LayoutUnit ascent;
  LayoutUnit descent;
};

}  // namespace mitto

#endif  // MITTO_FONTS_FONT_HEIGHT_H_
