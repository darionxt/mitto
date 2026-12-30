// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How much of a document's viewport changes its place from frame to frame, for
// the `layout-shift` entries of Layout Instability.
//
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.h
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.cc

#ifndef MITTO_DOM_LAYOUT_SHIFT_TRACKER_H_
#define MITTO_DOM_LAYOUT_SHIFT_TRACKER_H_

#include <stddef.h>
#include <stdint.h>

#include <unordered_map>

#include "base/time/time.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/layout_shift_region.h"
#include "mitto/layout/layout_shifts.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class Document;
class LayoutObject;
class LayoutView;
class Node;

// Blink measures the shifts of every document, as it goes over the boxes before
// each paint. Here a document is looked at from the first script on that asks
// for them, then in each frame that lays it out, scrolls or animates it.
class LayoutShiftTracker final
    : public cppgc::GarbageCollected<LayoutShiftTracker>,
      private LayoutShifts::Client {
 public:
  explicit LayoutShiftTracker(Document& document);
  LayoutShiftTracker(const LayoutShiftTracker&) = delete;
  LayoutShiftTracker& operator=(const LayoutShiftTracker&) = delete;
  ~LayoutShiftTracker() override;

  void Trace(cppgc::Visitor* visitor) const;

  // Somebody may observe other entries than before.
  void DidChangeObservers();

  // In a frame: the document is laid out for LayoutReason::kLayoutShift.
  void DidUpdateLayoutInFrame() { needs_look_ = true; }
  // NotifyPrePaintFinished(), after each layout of a frame.
  void NotifyPrePaintFinished();

  // Input at `time_stamp`, after which shifts are expected for a while. Those
  // while a button is down wait until it is up, and count as one then.
  void NotifyMouseDown(base::TimeTicks time_stamp);
  void NotifyMouseUp(base::TimeTicks time_stamp);
  void NotifyKeyDown(base::TimeTicks time_stamp);
  // The user has changed the value of a control.
  void NotifyChangeEvent();

  // Where the boxes were at the last look, or null if nobody asks.
  LayoutShifts* GetShifts() { return is_asked_ ? &shifts_ : nullptr; }

  // moveBefore() moves `root`.
  void WillMove(const Node& root);
  // With it goes the box of `node`. In Blink the box stays until the next one
  // takes its place, which starts from where it was.
  void WillMoveBox(const Node& node);
  // `node` has its next box.
  void DidAttachMovedBox(const Node& node);
  // `node` has left the document, alone or with one that it was in, so that its
  // next box is a new one.
  void DidRemoveNode(const Node& node);

 private:
  // One of the nodes that shifted most.
  struct Attribution {
    CPPGC_DISALLOW_NEW();

   public:
    Attribution();
    Attribution(const Attribution&);
    Attribution& operator=(const Attribution&);
    ~Attribution();

    void Trace(cppgc::Visitor* visitor) const;
    bool Encloses(const Attribution& other) const;
    // Of both rects together, in whole pixels.
    uint64_t Area() const;

    cppgc::WeakMember<Node> node;
    gfx::RectF old_visual_rect;
    gfx::RectF new_visual_rect;
  };

  // LayoutShifts::Client:
  void DidShift(const LayoutObject& object,
                const gfx::RectF& visible_old_rect,
                const gfx::RectF& visible_new_rect,
                float distance) override;

  // A node that WillMoveBox() got.
  struct MovedNode {
    CPPGC_DISALLOW_NEW();

   public:
    MovedNode();
    MovedNode(const MovedNode&);
    MovedNode& operator=(const MovedNode&);
    ~MovedNode();

    void Trace(cppgc::Visitor* visitor) const;

    cppgc::WeakMember<const Node> node;
    LayoutShifts::Geometry geometry;
  };

  bool IsObserved() const;
  // Finds what moved since the last look in the boxes as they are laid out.
  void Look(const LayoutView& view);
  void MaybeRecordAttribution(const Attribution& attribution);
  // Adds an entry, or holds the score back while a button is down.
  void MarkShift();
  void ReportShift(double score_delta);

  void UpdateInputTimestamps(base::TimeTicks time_stamp);
  bool HasRecentInput() const;

  const cppgc::WeakMember<Document> document_;
  bool is_asked_ = false;
  bool needs_look_ = false;
  LayoutShifts shifts_;
  // Whether what moves now is to be found again.
  bool keeps_moved_boxes_ = false;
  // Since the last look, and where in that list each node is that has neither
  // got its next box nor left the document.
  HeapValueVector<MovedNode> moved_nodes_;
  std::unordered_map<const void*, size_t> moved_node_indexes_;

  // Of the frame that runs.
  LayoutShiftRegion region_;
  float frame_max_distance_ = 0;
  HeapValueVector<Attribution> attributions_;

  // Null for no input yet: when the last one came, by its event, and when that
  // was handled.
  base::TimeTicks most_recent_input_timestamp_;
  base::TimeTicks most_recent_input_processing_timestamp_;
  // PointerdownPendingData.
  int pressed_mouse_buttons_ = 0;
  double pending_score_delta_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_SHIFT_TRACKER_H_
