// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What scroll-state() in a container query asks of the container:
// https://drafts.csswg.org/css-conditional-5/#scroll-state-container
//
// Upstream: third_party/blink/renderer/core/css/container_state.h

#ifndef MITTO_LAYOUT_CONTAINER_STATE_H_
#define MITTO_LAYOUT_CONTAINER_STATE_H_

namespace mitto {

// The ends of an axis: the left and the top, or the right and the bottom. In
// the container's writing direction, that of `inline-start` and `block-start`,
// or the other one.
inline constexpr unsigned kContainerEdgeNone = 0;
inline constexpr unsigned kContainerEdgeStart = 1 << 0;
inline constexpr unsigned kContainerEdgeEnd = 1 << 1;
inline constexpr unsigned kContainerEdgeBoth =
    kContainerEdgeStart | kContainerEdgeEnd;

// What one of the features holds for, along each axis.
struct ContainerEdges {
  bool operator==(const ContainerEdges&) const = default;

  bool IsNone() const { return !horizontal && !vertical; }

  unsigned horizontal = kContainerEdgeNone;
  unsigned vertical = kContainerEdgeNone;
};

struct ContainerState {
  bool operator==(const ContainerState&) const = default;

  // ContainerStuckPhysical: the edges of its scrollport that a sticky container
  // is kept at, one along each axis at most.
  ContainerEdges stuck;
  // ContainerSnappedFlags: both ends of each axis along which its scroller is
  // snapped to it.
  ContainerEdges snapped;
  // ContainerScrollableFlags: where it has more to scroll to.
  ContainerEdges scrollable;
  // ContainerScrolled: where the last relative scroll along each axis went.
  ContainerEdges scrolled;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_CONTAINER_STATE_H_
