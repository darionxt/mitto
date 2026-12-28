// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/non_overflowing_scroll_range.h

#ifndef MITTO_LAYOUT_NON_OVERFLOWING_SCROLL_RANGE_H_
#define MITTO_LAYOUT_NON_OVERFLOWING_SCROLL_RANGE_H_

#include "mitto/dom/element.h"
#include "mitto/layout/geometry/scroll_offset_range.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// How far the scrollers around the default anchor of a positioned box can be
// scrolled for the box to fit in its containing block with one of its
// position-try-fallbacks, or with its own style. See
// https://drafts.csswg.org/css-anchor-position-1/#fallback-apply
struct NonOverflowingScrollRange {
  CPPGC_DISALLOW_NEW();

 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(anchor_element); }

  PhysicalScrollRange containing_block_range;
  // The default anchor with that style, or null.
  cppgc::Member<const Element> anchor_element;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_NON_OVERFLOWING_SCROLL_RANGE_H_
