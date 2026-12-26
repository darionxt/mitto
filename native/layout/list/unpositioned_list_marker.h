// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An outside list marker that has no place yet.
//
// A list item can have either block children or inline children. Because
// BlockLayoutAlgorithm handles the former while the algorithm of lines handles
// the latter, a list marker can appear in either.
//
// To handle these two cases consistently, when list markers appear in these
// algorithms, they are set as "unpositioned" in the builder of the
// corresponding list item, and are handled after a child of it is laid out: at
// the first one that has a baseline, see ContentAlignmentBaseline() and
// AddToBox(), or else at the end, see AddToBoxWithoutLineBoxes().
//
// In addition, a marker makes its item non self-collapsing. If the BFC
// block-offset of the item isn't resolved after the marker was laid out, it is
// resolved then.
//
// Upstream: third_party/blink/renderer/core/layout/list/unpositioned_list_marker.h
// Upstream: third_party/blink/renderer/core/layout/list/unpositioned_list_marker.cc

#ifndef MITTO_LAYOUT_LIST_UNPOSITIONED_LIST_MARKER_H_
#define MITTO_LAYOUT_LIST_UNPOSITIONED_LIST_MARKER_H_

#include <optional>

#include "mitto/fonts/font_baseline.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/box_strut.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class BlockNode;
class BoxFragmentBuilder;
class ComputedStyle;
class ConstraintSpace;
class LayoutOutsideListMarker;
class LayoutResult;
class PhysicalFragment;

class UnpositionedListMarker final {
  CPPGC_STACK_ALLOCATED();

 public:
  UnpositionedListMarker() = default;
  explicit UnpositionedListMarker(const BlockNode& node);

  explicit operator bool() const { return marker_; }

  // Returns the baseline that the list-marker should place itself along.
  //
  // |std::nullopt| indicates that the child |content| does not have a baseline
  // to align to, and that caller should try next child, or use the
  // |AddToBoxWithoutLineBoxes()| method.
  std::optional<LayoutUnit> ContentAlignmentBaseline(
      const ConstraintSpace& space,
      const PhysicalFragment& content) const;

  // Add a fragment for an outside list marker.
  void AddToBox(const ConstraintSpace& space,
                FontBaseline baseline_type,
                const BoxStrut& border_scrollbar_padding,
                const LayoutResult& marker_layout_result,
                LayoutUnit content_baseline,
                LayoutUnit* block_offset,
                BoxFragmentBuilder* container_builder) const;

  // Add a fragment for an outside list marker when the list item has no line
  // boxes. Also adjust |intrinsic_block_size| if it was smaller than the list
  // marker.
  void AddToBoxWithoutLineBoxes(const ConstraintSpace& space,
                                const LayoutResult& marker_layout_result,
                                BoxFragmentBuilder* container_builder,
                                LayoutUnit* intrinsic_block_size) const;

  LayoutUnit InlineOffset(LayoutUnit marker_inline_size) const;

  const LayoutResult* Layout(const ConstraintSpace& parent_space,
                             const ComputedStyle& parent_style) const;

 private:
  LayoutUnit ComputeIntrudedFloatOffset(
      const ConstraintSpace& space,
      const BoxFragmentBuilder& container_builder,
      const BoxStrut& border_scrollbar_padding,
      LayoutUnit marker_block_offset) const;

  LayoutOutsideListMarker* marker_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_UNPOSITIONED_LIST_MARKER_H_
