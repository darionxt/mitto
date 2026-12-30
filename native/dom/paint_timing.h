// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// When a document first painted something, a text or an image, and what the
// largest of those and those of elements with `elementtiming` are: Paint
// Timing, Largest Contentful Paint and Element Timing.
//
// Blink's painters tell it of each. A Page paints nothing, so it looks at the
// boxes at the end of a frame, but not of each: until a frame has painted
// content, once the document has loaded, and otherwise only while somebody
// observes entries that another frame could bring. What it first finds after
// the load has the times of the frame that would have painted it first, for
// which each frame that something new comes with keeps its times.
//
// Upstream: third_party/blink/renderer/core/paint/timing/element_timing.cc
// Upstream: third_party/blink/renderer/core/paint/timing/image_paint_timing_detector.cc
// Upstream: third_party/blink/renderer/core/paint/timing/largest_contentful_paint_calculator.cc
// Upstream: third_party/blink/renderer/core/paint/timing/largest_contentful_paint_manager.cc
// Upstream: third_party/blink/renderer/core/paint/timing/paint_timing.cc
// Upstream: third_party/blink/renderer/core/paint/timing/paint_timing.h
// Upstream: third_party/blink/renderer/core/paint/timing/paint_timing_detector.cc
// Upstream: third_party/blink/renderer/core/paint/timing/paint_timing_record.cc
// Upstream: third_party/blink/renderer/core/paint/timing/text_paint_timing_detector.cc

#ifndef MITTO_DOM_PAINT_TIMING_H_
#define MITTO_DOM_PAINT_TIMING_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/time/time.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/scrollable_area.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/allocation.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class LayoutObject;
class Node;
class Performance;
class Resource;
struct StyleChangeTask;

class PaintTiming final : public cppgc::GarbageCollected<PaintTiming> {
 public:
  explicit PaintTiming(Document& document);
  PaintTiming(const PaintTiming&) = delete;
  PaintTiming& operator=(const PaintTiming&) = delete;
  ~PaintTiming();

  void Trace(cppgc::Visitor* visitor) const;

  // The document renders from now on.
  void DidBeginRendering();
  // Its load event has fired.
  void DidDispatchLoadEvent();
  // Somebody observes other entries than before.
  void DidChangeObservers();

  // A text or an image has come into the document. Gives the number of the
  // frame that can first paint it, from 1 up, which the node keeps.
  uint32_t DidInsertContent();
  // An image has loaded, or failed to.
  void DidLoadImage(Resource& image);
  // A font has come, or the time is over that text waits for it without a
  // stand-in. Gives the number of the frame that can first paint that text.
  uint32_t DidEndWaitForFont();
  // The number of the frame that comes next, or runs.
  static constexpr uint32_t kFirstFrame = 1;
  uint32_t NextFrame() const { return next_frame_; }

  // Whether Blink may have had a frame after `change` that the Page has not. It
  // gives the elements their boxes.
  bool MayHaveLeftOutFrameSince(const StyleChangeTask& change) const;

  // In a frame: the document is laid out for LayoutReason::kPaintTiming.
  void DidUpdateLayoutInFrame() { needs_look_ = true; }
  // PaintTiming::MarkPaintTiming(), at the end of a frame.
  void NotifyPaintFinished();

  // Input to the document ends its largest paint, and so does its user's
  // scroll.
  void NotifyInputEvent();
  void NotifyScroll(ScrollType type);

 private:
  class Painter;

  // What a frame that something came with has in its entries.
  struct FrameTimes {
    // When the first of it came.
    base::TimeTicks first_content;
    base::TimeTicks rendering_update_end;
    // Null until the display has shown it.
    base::TimeTicks presentation;
  };

  // PaintTimingRecord, and ElementTimingInfo: a text or an image.
  struct Record {
    CPPGC_DISALLOW_NEW();

   public:
    Record();
    Record(const Record&);
    Record& operator=(const Record&);
    ~Record();

    void Trace(cppgc::Visitor* visitor) const;
    // Has an entry come for `element`, by what its attributes say now.
    void SetElementForTiming(Element& element);
    // Whether the node has another box by now, or none, so that this counts for
    // nothing but Element Timing.
    bool WasNodeRemoved() const;

    // The number of the frame that painted it.
    uint32_t frame = 0;
    // The node of its box, or the element that has the background, and the box
    // of that.
    cppgc::WeakMember<Node> node;
    cppgc::WeakMember<const LayoutObject> node_box;
    // 0 for none that can be the largest.
    uint64_t size = 0;
    base::TimeTicks load_time;
    // Of an image, null for a text.
    cppgc::Member<Resource> image;
    // The element that has an entry of its own for it, or null, with its
    // `elementtiming` and its ID as of the paint, and what of it is in the
    // viewport of the frame then.
    cppgc::Member<Element> element_for_timing;
    std::u16string identifier;
    std::u16string id;
    gfx::RectF intersection_rect;
    gfx::Size natural_size;
  };

  // The image of a box that is recorded.
  struct RecordedImage {
    CPPGC_DISALLOW_NEW();

   public:
    RecordedImage();
    RecordedImage(const RecordedImage&);
    RecordedImage& operator=(const RecordedImage&);
    ~RecordedImage();

    void Trace(cppgc::Visitor* visitor) const;

    cppgc::WeakMember<const LayoutObject> object;
    cppgc::WeakMember<const Resource> image;
    bool is_for_largest_paint = false;
    bool is_for_element_timing = false;
    // Where it was painted without showing.
    std::optional<PhysicalRect> hidden_at;
  };

  // PresentationCallbackData: what waits until the display shows a frame.
  struct PendingEntries {
    CPPGC_DISALLOW_NEW();

   public:
    PendingEntries();
    PendingEntries(const PendingEntries&);
    PendingEntries(PendingEntries&&);
    PendingEntries& operator=(const PendingEntries&);
    PendingEntries& operator=(PendingEntries&&);
    ~PendingEntries();

    void Trace(cppgc::Visitor* visitor) const;

    // Whether the display has shown each of its frames.
    bool WerePresented() const;

    // The frame that looked, and the times of each since the look before.
    uint32_t frame = 0;
    uint32_t first_frame = 0;
    std::vector<FrameTimes> frames;
    // Whether that is the look that came after the load.
    bool is_after_load = false;
    // Whether a task that calls Flush() for them waits.
    bool is_flush_posted = false;
    bool has_first_paint = false;
    bool has_first_contentful_paint = false;
    HeapValueVector<Record> records;
  };

  enum class LookAfterLoad {
    kNone,
    // What the look has had load is not known yet.
    kAwaitsPresentation,
    kDone,
  };

  // The one place that says which frames pay for a look at the boxes besides
  // the one after the load.
  bool LooksAtEachChange() const;
  // Whether what the document gets now is looked at only once it has loaded,
  // and then wants the times of its frame.
  bool KeepsFrameTimes() const;
  void RequestLook();
  // Something has come that the next frame would paint first. Gives its number.
  uint32_t NoteNewContent();
  // Has DidPresentFrame() hear when the display shows the frame that runs, or
  // the next.
  void AwaitPresentation(uint32_t frame);
  void DidPresentFrame(uint32_t frame, base::TimeTicks presentation_time);
  // Has Flush() give out `entries`, all of whose frames were shown.
  void PostFlush(PendingEntries& entries);

  // Looks at what the frame would paint.
  void Look();
  // PaintTiming::FlushPaintTimingsOnFramePresentedCallback(), of what the look
  // in `frame` found.
  void Flush(uint32_t frame);
  void FlushElementTiming(Performance& performance,
                          const Record& record,
                          const DOMPaintTimingInfo& info);
  // LargestContentfulPaintCalculator::OnFramePresented(), of those of `records`
  // that one frame painted.
  void FlushLargestPaint(Performance& performance,
                         const HeapValueVector<Record>& records,
                         base::span<const size_t> painted,
                         const DOMPaintTimingInfo& info);

  const cppgc::WeakMember<Document> document_;

  bool has_first_paint_ = false;
  bool has_first_contentful_paint_ = false;
  bool had_input_or_scroll_ = false;
  bool did_load_ = false;
  bool needs_look_ = false;
  LookAfterLoad look_after_load_ = LookAfterLoad::kNone;

  // The number of the next frame that something comes with, and of the last one
  // that this looked at the boxes in, 0 for none.
  uint32_t next_frame_ = kFirstFrame;
  uint32_t last_look_ = 0;
  base::TimeTicks time_of_last_look_;
  // When the first of what is new since the last frame came, or null.
  base::TimeTicks new_content_time_;
  // Of the frames since that look.
  std::vector<FrameTimes> frames_;

  // When the last entries that wait for that are given out.
  base::TimeTicks last_flush_time_;

  HeapValueVector<RecordedImage> recorded_images_;
  HeapValueVector<PendingEntries> pending_entries_;
  // Those that still loaded after the look that came after the load. The boxes
  // are looked at again as each has come.
  WeakHeapVector<Resource> awaited_images_;

  // Of the largest text and image that a frame has shown, and of the entry that
  // was last given out.
  Record largest_text_;
  Record largest_image_;
  uint64_t largest_reported_size_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_PAINT_TIMING_H_
