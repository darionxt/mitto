// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Finds the snap areas and the scroll-initial-target of each scroll container
// after a layout. Blink's fragments carry them up to their container as they
// are built. Here one walk of the boxes finds them, which only a document whose
// CSS names the properties has.
//
// Upstream: third_party/blink/renderer/core/layout/fragment_builder.cc
// Upstream: third_party/blink/renderer/core/page/scrolling/snap_coordinator.cc
// Upstream: third_party/blink/renderer/core/page/scrolling/snap_coordinator.h
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc

#ifndef MITTO_LAYOUT_SNAP_COORDINATOR_H_
#define MITTO_LAYOUT_SNAP_COORDINATOR_H_

namespace mitto {

class LayoutView;

namespace snap_coordinator {

// Whether a box in the tree of `view` has a `scroll-snap-type` or a
// `scroll-initial-target`, by which a layout may scroll something.
bool HasScrollSnapping(const LayoutView& view);

// PaintLayerScrollableArea::ApplyScrollStart(), at the end of a layout: each
// scroll container that nothing has scrolled yet starts at the first
// `scroll-initial-target` in it.
void ApplyScrollInitialTargets(LayoutView& view);

// LocalFrameView::ExecutePendingSnapUpdates(): each scroll container with
// `scroll-snap-type` learns where its areas are, and snaps if any of them or
// the container itself is another than before.
void UpdateSnapContainers(LayoutView& view);

}  // namespace snap_coordinator

}  // namespace mitto

#endif  // MITTO_LAYOUT_SNAP_COORDINATOR_H_
