// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_shift_region.cc

#include "mitto/layout/layout_shift_region.h"

#include <algorithm>
#include <bit>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// A contiguous range of one or more basic intervals, by the indexes of the
// first and the last.
struct Segment {
  size_t first_interval;
  size_t last_interval;
};

// A rect starts to intersect the sweep line, or ceases to.
struct SweepEvent {
  int x;
  bool is_start;
  // Where the rect intersects the sweep line.
  Segment y_segment;
};

// The adjacent intervals on the y-axis whose endpoints are the tops and the
// bottoms of all rects.
class BasicIntervals {
 public:
  explicit BasicIntervals(base::span<const gfx::Rect> rects) {
    endpoints_.reserve(rects.size() * 2);
    for (const gfx::Rect& rect : rects) {
      endpoints_.push_back(rect.y());
      endpoints_.push_back(rect.bottom());
    }
    std::ranges::sort(endpoints_);
    const auto repeated = std::ranges::unique(endpoints_);
    endpoints_.erase(repeated.begin(), repeated.end());
  }

  size_t NumIntervals() const { return endpoints_.size() - 1; }

  Segment SegmentFromEndpoints(int start, int end) const {
    return {IndexOf(start), IndexOf(end) - 1};
  }

  int64_t SegmentLength(const Segment& segment) const {
    return int64_t{endpoints_[segment.last_interval + 1]} -
           endpoints_[segment.first_interval];
  }

 private:
  size_t IndexOf(int endpoint) const {
    return static_cast<size_t>(std::ranges::lower_bound(endpoints_, endpoint) -
                               endpoints_.begin());
  }

  std::vector<int> endpoints_;
};

// An array-backed, weight-balanced binary tree whose leaves represent the basic
// intervals. Every other node represents the union of its children's.
class SegmentTree {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit SegmentTree(const BasicIntervals& intervals)
      : intervals_(intervals),
        nodes_(std::bit_ceil(intervals.NumIntervals()) * 2 - 1) {}

  // Marks the smallest set of nodes that make up `segment`: each node that is
  // all in it, but whose parent isn't. There are only O(log n) in the set.
  void RefSegment(const Segment& segment) {
    Visit(0, RootSegment(), segment, 1);
  }
  void DerefSegment(const Segment& segment) {
    Visit(0, RootSegment(), segment, -1);
  }

  // Of all segments that are marked, together.
  int64_t ActiveLength() const { return nodes_.front().active_length; }

 private:
  struct Node {
    // How many marked segments, of rects that intersect the sweep line, contain
    // all of this node but not of its parent.
    int ref_count = 0;
    // The length of the marked intervals in this node's subtree.
    int64_t active_length = 0;
  };

  static size_t LeftChild(size_t node_index) { return node_index * 2 + 1; }
  static size_t RightChild(size_t node_index) { return node_index * 2 + 2; }

  Segment RootSegment() const { return {0, intervals_->NumIntervals() - 1}; }

  int64_t ComputeActiveLength(size_t node_index,
                              const Segment& node_segment) const {
    // A segment that covers all of this node makes all of it count.
    if (nodes_[node_index].ref_count > 0) {
      return intervals_->SegmentLength(node_segment);
    }
    if (node_segment.last_interval > node_segment.first_interval) {
      return nodes_[LeftChild(node_index)].active_length +
             nodes_[RightChild(node_index)].active_length;
    }
    return 0;
  }

  // Goes down to the nodes that make up `query_segment`, which is in
  // `node_segment`, the interval of the node. That is worked out on the way,
  // which saves the space for it in the node.
  void Visit(size_t node_index,
             const Segment& node_segment,
             const Segment& query_segment,
             int ref_count_delta) {
    const auto [node_low, node_high] = node_segment;
    const auto [query_low, query_high] = query_segment;
    DCHECK_GE(query_low, node_low);
    DCHECK_LE(query_high, node_high);

    if (node_low == query_low && node_high == query_high) {
      nodes_[node_index].ref_count += ref_count_delta;
    } else {
      // The last interval of the left subtree, and the first of the right one.
      const size_t lower_mid = (node_low + node_high) / 2;
      const size_t upper_mid = lower_mid + 1;
      if (query_low <= lower_mid) {
        Visit(LeftChild(node_index), {node_low, lower_mid},
              {query_low, std::min(query_high, lower_mid)}, ref_count_delta);
      }
      if (query_high >= upper_mid) {
        Visit(RightChild(node_index), {upper_mid, node_high},
              {std::max(query_low, upper_mid), query_high}, ref_count_delta);
      }
    }
    nodes_[node_index].active_length =
        ComputeActiveLength(node_index, node_segment);
  }

  const raw_ref<const BasicIntervals> intervals_;
  std::vector<Node> nodes_;
};

uint64_t Sweep(base::span<const gfx::Rect> rects) {
  const BasicIntervals intervals(rects);
  std::vector<SweepEvent> events;
  events.reserve(rects.size() * 2);
  for (const gfx::Rect& rect : rects) {
    const Segment segment =
        intervals.SegmentFromEndpoints(rect.y(), rect.bottom());
    events.push_back({rect.x(), /*is_start=*/true, segment});
    events.push_back({rect.right(), /*is_start=*/false, segment});
  }
  std::ranges::stable_sort(events, {}, &SweepEvent::x);

  SegmentTree tree(intervals);
  uint64_t area = 0;
  int sweep_x = events.front().x;
  for (const SweepEvent& event : events) {
    area += static_cast<uint64_t>(int64_t{event.x} - sweep_x) *
            static_cast<uint64_t>(tree.ActiveLength());
    sweep_x = event.x;
    if (event.is_start) {
      tree.RefSegment(event.y_segment);
    } else {
      tree.DerefSegment(event.y_segment);
    }
  }
  return area;
}

}  // namespace

LayoutShiftRegion::LayoutShiftRegion() = default;
LayoutShiftRegion::~LayoutShiftRegion() = default;

void LayoutShiftRegion::AddRect(const gfx::Rect& rect) {
  if (!rect.IsEmpty()) {
    rects_.push_back(rect);
  }
}

uint64_t LayoutShiftRegion::Area() const {
  if (rects_.empty()) {
    return 0;
  }
  return rects_.size() == 1 ? rects_.front().size().Area64() : Sweep(rects_);
}

}  // namespace mitto
