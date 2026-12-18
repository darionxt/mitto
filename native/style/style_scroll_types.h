// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a style says of how its box scrolls and snaps, and of the timelines that
// go by it.
//
// Upstream: cc/input/scroll_snap_data.h
// Upstream: third_party/blink/renderer/core/animation/timeline_inset.h

#ifndef MITTO_STYLE_STYLE_SCROLL_TYPES_H_
#define MITTO_STYLE_STYLE_SCROLL_TYPES_H_

#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"

namespace mitto {

// scroll-snap-type.
struct ScrollSnapType {
  bool is_none = true;
  SnapAxis axis = SnapAxis::kBoth;
  SnapStrictness strictness = SnapStrictness::kProximity;

  bool operator==(const ScrollSnapType&) const = default;
};

// scroll-snap-align.
struct ScrollSnapAlign {
  SnapAlignment block = SnapAlignment::kNone;
  SnapAlignment inline_ = SnapAlignment::kNone;

  bool operator==(const ScrollSnapAlign&) const = default;
};

// One of view-timeline-inset, from the edges of the scroller.
struct TimelineInset {
  Length start;
  Length end;

  bool operator==(const TimelineInset&) const = default;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_SCROLL_TYPES_H_
