// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Puts each character of a <text> where its attributes say, or on the path of
// its <textPath>, after the lines have put them as they do those of any block.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_layout_algorithm.cc

#ifndef MITTO_LAYOUT_SVG_SVG_TEXT_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_SVG_SVG_TEXT_LAYOUT_ALGORITHM_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "mitto/geometry/physical_size.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class PathPositionMapper;
struct SvgTextContentRange;

class SvgTextLayoutAlgorithm {
  CPPGC_STACK_ALLOCATED();

 public:
  SvgTextLayoutAlgorithm(InlineNode node, WritingMode writing_mode);
  SvgTextLayoutAlgorithm(const SvgTextLayoutAlgorithm&) = delete;
  SvgTextLayoutAlgorithm& operator=(const SvgTextLayoutAlgorithm&) = delete;
  ~SvgTextLayoutAlgorithm();

  // Gives each text of `items` its SvgFragmentData. Returns how far the <text>
  // reaches to the right and downwards.
  PhysicalSize Layout(const FragmentItemsBuilder& builder,
                      FragmentItemsBuilder::ItemWithOffsetList& items);

 private:
  using ItemWithOffsetList = FragmentItemsBuilder::ItemWithOffsetList;

  // What the specification's "result" has of a character.
  struct SvgPerCharacterInfo {
    float x = 0;
    float y = 0;
    float rotate = 0;
    // Whether it is not the first one that its glyphs stand for.
    bool middle = false;
    bool anchored_chunk = false;
    // Whether it is outside its path, or its <textPath> has none.
    bool hidden = false;
    bool in_text_path = false;

    bool text_length_resolved = false;
    float inline_size = 0;
    float length_adjust_scale = 1;
    float text_length_shift_x = 0;
    float text_length_shift_y = 0;
    // How far it is from its path, which SvgFragmentData takes.
    float baseline_shift = 0;
    uint32_t item_index = 0;
  };

  void SetFlags(const FragmentItemsBuilder& builder,
                const ItemWithOffsetList& items);
  void AdjustPositionsDxDy(const ItemWithOffsetList& items);
  void ApplyTextLengthAttribute(const ItemWithOffsetList& items);
  void ResolveTextLength(
      const ItemWithOffsetList& items,
      const SvgTextContentRange& range,
      std::vector<uint32_t>& resolved_descendant_node_starts);
  void AdjustPositionsXY(const ItemWithOffsetList& items);
  void ApplyAnchoring(const ItemWithOffsetList& items);
  void PositionOnPath(const ItemWithOffsetList& items);
  void PositionCharacterOnPath(float scaling_factor,
                               PathPositionMapper* path_mapper,
                               SvgPerCharacterInfo& info) const;
  PhysicalSize WriteBackToFragmentItems(ItemWithOffsetList& items) const;

  bool IsHorizontal() const {
    return inline_direction_ == PhysicalDirection::kRight;
  }
  bool IsVerticalDownward() const {
    return inline_direction_ == PhysicalDirection::kDown;
  }
  // Where the character is along the line, and a move along it.
  float InlinePositionOf(const SvgPerCharacterInfo& info) const;
  void MoveInInlineDirection(SvgPerCharacterInfo& info, float shift) const;

  float ScalingFactorAt(const ItemWithOffsetList& items,
                        uint32_t addressable_index) const;
  bool IsFirstCharacterInTextPath(uint32_t index) const;

  InlineNode inline_node_;
  const PhysicalDirection inline_direction_;

  // This data member represents "result" defined in the specification, but it
  // contains only addressable characters.
  //
  // This is built from FragmentItem text sequence. For example, if the input
  // is two FragmentItems like:
  //  0: <code point 1>, <a lead surrogate>
  //  1: <a trail surrogate>, <code point 2>
  // it produces four entries for <code point 1>, <a lead surrogate>,
  // <a trail surrogate>, and <code point 2>.
  std::vector<SvgPerCharacterInfo> result_;

  // This data member represents "CSS_positions" defined in the specification,
  // but it contains only addressable characters.
  std::vector<gfx::PointF> css_positions_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_TEXT_LAYOUT_ALGORITHM_H_
