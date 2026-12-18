// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/line_utils.h"

namespace mitto {

FontHeight CalculateLeadingSpace(const LayoutUnit& line_height,
                                 const FontHeight& current_height) {
  // Blink floors the ascent's half so that its text dumps match those of its
  // legacy layout.
  LayoutUnit ascent_leading_spacing{
      ((line_height - current_height.LineHeight()) / 2).Floor()};
  LayoutUnit descent_leading_spacing =
      line_height - current_height.LineHeight() - ascent_leading_spacing;
  return FontHeight(ascent_leading_spacing, descent_leading_spacing);
}

}  // namespace mitto
