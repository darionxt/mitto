// Copyright 2015 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the alignment properties: align-content and justify-content,
// and align-items, align-self, justify-items and justify-self; and of
// flex-wrap.
//
// Upstream: third_party/blink/renderer/core/style/style_content_alignment_data.h
// Upstream: third_party/blink/renderer/core/style/style_flex_wrap_data.h
// Upstream: third_party/blink/renderer/core/style/style_self_alignment_data.h

#ifndef MITTO_STYLE_STYLE_ALIGNMENT_DATA_H_
#define MITTO_STYLE_STYLE_ALIGNMENT_DATA_H_

#include "mitto/style/computed_style_constants.h"

namespace mitto {

// align-content and justify-content:
// <content-distribution> || [ <overflow-position>? && <content-position> ]
class StyleContentAlignmentData {
 public:
  constexpr StyleContentAlignmentData(
      ContentPosition position,
      ContentDistributionType distribution,
      OverflowAlignment overflow = OverflowAlignment::kDefault)
      : position_(position), distribution_(distribution), overflow_(overflow) {}

  bool operator==(const StyleContentAlignmentData& other) const = default;

  ContentPosition GetComputedPosition() const { return position_; }
  // Returns the used position, which is the keyword that we are actually using
  // internally. In the case of 'flex-start'/'flex-end', it aliases to
  // 'flow-start'/'flow-end', which is what we use internally.
  ContentPosition GetUsedPosition() const {
    switch (position_) {
      case ContentPosition::kFlexStart:
        return ContentPosition::kFlowStart;
      case ContentPosition::kFlexEnd:
        return ContentPosition::kFlowEnd;
      default:
        return position_;
    }
  }
  ContentDistributionType Distribution() const { return distribution_; }
  OverflowAlignment Overflow() const { return overflow_; }

 private:
  ContentPosition position_;
  ContentDistributionType distribution_;
  OverflowAlignment overflow_;
};

// align-items, align-self, justify-items and justify-self:
// [ <self-position> && <overflow-position>? ]
// | [ legacy && [ left | right | center ] ]
class StyleSelfAlignmentData {
 public:
  constexpr StyleSelfAlignmentData(
      ItemPosition position,
      OverflowAlignment overflow,
      ItemPositionType position_type = ItemPositionType::kNonLegacy)
      : position_(position),
        position_type_(position_type),
        overflow_(overflow) {}

  bool operator==(const StyleSelfAlignmentData& other) const = default;

  ItemPosition GetComputedPosition() const { return position_; }
  // Returns the used position, which is the keyword that we are actually using
  // internally. In the case of 'flex-start'/'flex-end', it aliases to
  // 'flow-start'/'flow-end', which is what we use internally.
  ItemPosition GetUsedPosition() const {
    switch (position_) {
      case ItemPosition::kFlexStart:
        return ItemPosition::kFlowStart;
      case ItemPosition::kFlexEnd:
        return ItemPosition::kFlowEnd;
      default:
        return position_;
    }
  }
  // Whether the value has the `legacy` keyword.
  ItemPositionType PositionType() const { return position_type_; }
  OverflowAlignment Overflow() const { return overflow_; }

 private:
  ItemPosition position_;
  ItemPositionType position_type_;
  OverflowAlignment overflow_;
};

// flex-wrap.
class StyleFlexWrapData {
 public:
  // `is_balanced` goes with a mode that wraps.
  explicit constexpr StyleFlexWrapData(FlexWrapMode wrap_mode,
                                       bool is_balanced = false)
      : wrap_mode_(wrap_mode), is_balanced_(is_balanced) {}

  constexpr bool operator==(const StyleFlexWrapData&) const = default;

  FlexWrapMode GetWrapMode() const { return wrap_mode_; }
  bool IsBalanced() const { return is_balanced_; }

 private:
  FlexWrapMode wrap_mode_;
  bool is_balanced_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_ALIGNMENT_DATA_H_
