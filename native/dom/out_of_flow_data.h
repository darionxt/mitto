// Copyright 2024 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layouts of a positioned element go by from one frame to the next:
// which of its position-try-fallbacks it had when it last fit, which it keeps
// as long as that fits, and how far the scrollers around its anchors were
// scrolled when it was placed:
// https://drafts.csswg.org/css-anchor-position-1/#last-successful-position-option
// https://drafts.csswg.org/css-anchor-position-1/#remembered-scroll-offset
//
// Upstream: third_party/blink/renderer/core/css/out_of_flow_data.h
// Upstream: third_party/blink/renderer/core/css/out_of_flow_data.cc
// Upstream: third_party/blink/renderer/core/css/successful_position_fallback.h
// Upstream: third_party/blink/renderer/core/css/successful_position_fallback.cc

#ifndef MITTO_DOM_OUT_OF_FLOW_DATA_H_
#define MITTO_DOM_OUT_OF_FLOW_DATA_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;

enum class RememberedScrollOffsetType { kLayout, kRangeAdjustment };

class OutOfFlowData final : public cppgc::GarbageCollected<OutOfFlowData> {
 public:
  // How far the scrollers around an anchor are scrolled.
  struct ScrollOffsetPair {
    bool operator==(const ScrollOffsetPair&) const = default;

    // What a layout takes off the place of the anchor.
    PhysicalOffset for_layout;
    // That, and how far an anchored box around the anchor goes with its own
    // anchor, which its place in layout has in it already.
    PhysicalOffset for_range_adjustment;
  };

  // That of each anchor that the style of the element asked for.
  class RememberedScrollOffsets final
      : public cppgc::GarbageCollected<RememberedScrollOffsets> {
   public:
    RememberedScrollOffsets();
    RememberedScrollOffsets(const RememberedScrollOffsets&) = delete;
    RememberedScrollOffsets& operator=(const RememberedScrollOffsets&) = delete;
    ~RememberedScrollOffsets();

    void Trace(cppgc::Visitor* visitor) const;

    std::optional<ScrollOffsetPair> GetOffsetsForAnchor(
        const Element* anchor) const;
    // Zero along the axes that are not needed, and for another anchor.
    PhysicalOffset GetOffset(const Element* anchor,
                             RememberedScrollOffsetType type,
                             bool needs_x,
                             bool needs_y) const;
    void SetOffsetsForAnchor(const Element& anchor,
                             const ScrollOffsetPair& offsets);

    bool IsSameAs(const RememberedScrollOffsets& other) const;

   private:
    struct AnchorOffsets {
      CPPGC_DISALLOW_NEW();

     public:
      void Trace(cppgc::Visitor* visitor) const;

      cppgc::WeakMember<const Element> anchor;
      ScrollOffsetPair offsets;
    };

    // Whether `other` has the offsets of each anchor that this one has.
    bool IsPartOf(const RememberedScrollOffsets& other) const;

    HeapValueVector<AnchorOffsets> offsets_;
  };

  // The @position-try rules that the fallbacks name, in their order, with null
  // for one that is not there or that is no rule.
  using TrySets = std::vector<scoped_refptr<const CssPropertyValueSet>>;

  // What anchored() in @container asks for: the fallback that the element's
  // style is of, whether or not that is the one that counts in the end.
  struct AnchoredFallback {
    PositionTryFallback fallback;
    // Of the block that contains the element's box.
    WritingDirectionMode container_writing_direction;
  };

  OutOfFlowData();
  OutOfFlowData(const OutOfFlowData&) = delete;
  OutOfFlowData& operator=(const OutOfFlowData&) = delete;
  ~OutOfFlowData();

  void Trace(cppgc::Visitor* visitor) const;

  // For each layout: the fallback of that `index` fits, or the style without
  // any for nullopt. Returns whether it was another one so far.
  bool SetPendingFallback(scoped_refptr<const PositionTryFallbacks> fallbacks,
                          TrySets try_sets,
                          std::optional<size_t> index);
  // None of them fits.
  void ClearPendingFallback() { pending_ = {}; }

  // ApplyPendingSuccessfulPositionFallbackAndAnchorScrollShift(), at the time
  // of the resize observers: what the last layout chose, and the scroll offsets
  // that it went by, count from now on. `style` is that of the element's box,
  // and null where it has none out of the flow. `try_sets` are the rules as
  // they are now. Returns whether what was chosen before counts no more, after
  // which the box needs another layout.
  bool ApplyPendingFallback(const ComputedStyle* style,
                            const TrySets& try_sets);

  bool HasLastSuccessfulFallback() const { return !!last_.fallbacks; }
  // Whether there is one that fit for a box with that style.
  bool HasLastSuccessfulFallback(const ComputedStyle& style) const;
  // Nullopt for the style without a fallback.
  std::optional<size_t> LastSuccessfulIndex() const { return last_.index; }

  // By which each layout places the element, or null for those of the time of
  // the layout.
  const RememberedScrollOffsets* GetRememberedScrollOffsets() const {
    return remembered_scroll_offsets_.Get();
  }
  // Those that the last layout went by.
  const RememberedScrollOffsets* GetSpeculativeRememberedScrollOffsets() const;
  // For each layout: the ones that it used, or null for none. Returns whether
  // there are some, and others than so far.
  bool SetPendingRememberedScrollOffsets(const RememberedScrollOffsets* used);
  void ClearRememberedScrollOffsets();

  // DisplayLocksAffectedByAnchors(): the elements with a DisplayLockContext
  // that have an anchor in them, or are one, by which the last layout placed
  // the element. One that is gone is null.
  const WeakHeapVector<Element>& ElementsWithLockOfAnchors() const {
    return elements_with_lock_of_anchors_;
  }
  bool HasSameLocksOfAnchors(
      const HeapValueVector<cppgc::Member<Element>>& elements) const;
  void SetElementsWithLockOfAnchors(
      const HeapValueVector<cppgc::Member<Element>>& elements);

  // Null for the style without a fallback, and for an element that is no
  // container for anchored().
  const AnchoredFallback* GetAnchoredFallback() const {
    return anchored_fallback_ ? &*anchored_fallback_ : nullptr;
  }
  void SetAnchoredFallback(PositionTryFallback fallback,
                           WritingDirectionMode container_writing_direction);
  // Returns whether there was one.
  bool ClearAnchoredFallback();

 private:
  struct SuccessfulFallback {
    SuccessfulFallback();
    SuccessfulFallback(const SuccessfulFallback&);
    SuccessfulFallback& operator=(const SuccessfulFallback&);
    ~SuccessfulFallback();

    bool operator==(const SuccessfulFallback& other) const;

    // Null for none.
    scoped_refptr<const PositionTryFallbacks> fallbacks;
    TrySets try_sets;
    std::optional<size_t> index;
  };

  // ResetAnchorData().
  void Reset();

  SuccessfulFallback last_;
  SuccessfulFallback pending_;
  cppgc::Member<const RememberedScrollOffsets> remembered_scroll_offsets_;
  cppgc::Member<const RememberedScrollOffsets>
      pending_remembered_scroll_offsets_;
  std::optional<AnchoredFallback> anchored_fallback_;
  WeakHeapVector<Element> elements_with_lock_of_anchors_;
};

}  // namespace mitto

#endif  // MITTO_DOM_OUT_OF_FLOW_DATA_H_
