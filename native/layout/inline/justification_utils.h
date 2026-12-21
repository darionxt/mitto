// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// `text-align: justify`: the space a line has left, shared among the places in
// its text that take it.
//
// Upstream: third_party/blink/renderer/core/layout/inline/justification_utils.h
// Upstream: third_party/blink/renderer/core/layout/inline/justification_utils.cc

#ifndef MITTO_LAYOUT_INLINE_JUSTIFICATION_UTILS_H_
#define MITTO_LAYOUT_INLINE_JUSTIFICATION_UTILS_H_

#include <optional>

#include "mitto/geometry/layout_unit.h"

namespace mitto {

class LineInfo;

// Blink also justifies the bases and texts of ruby, and SVG text, which come
// with them.
enum class JustificationTarget {
  kNormal,
};

// Justifies the items of `line_info` by `space`. Returns the offset of the
// line, or nullopt if it cannot be justified, and aligns to the start then.
std::optional<LayoutUnit> ApplyJustification(LayoutUnit space,
                                             JustificationTarget target,
                                             LineInfo* line_info);

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_JUSTIFICATION_UTILS_H_
