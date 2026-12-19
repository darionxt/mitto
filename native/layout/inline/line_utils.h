// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the lines of a block share: the half-leading of a box.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_utils.h
// Upstream: third_party/blink/renderer/core/layout/inline/line_utils.cc

#ifndef MITTO_LAYOUT_INLINE_LINE_UTILS_H_
#define MITTO_LAYOUT_INLINE_LINE_UTILS_H_

#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"

namespace mitto {

// Given the expected line-height property of `line_height`, the metrics of the
// font for a inline box `current_height`, compute the half-leading height that
// should be added to the ascent and descent directions separately.
// https://drafts.csswg.org/css2/#leading.
FontHeight CalculateLeadingSpace(const LayoutUnit& line_height,
                                 const FontHeight& current_height);

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_UTILS_H_
