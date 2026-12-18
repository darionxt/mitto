// Copyright 2015 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a style aligns boxes and wraps the lines of a flex container.
//
// Upstream: third_party/blink/renderer/core/style/style_content_alignment_data.h
// Upstream: third_party/blink/renderer/core/style/style_flex_wrap_data.h
// Upstream: third_party/blink/renderer/core/style/style_self_alignment_data.h

#ifndef MITTO_STYLE_STYLE_ALIGNMENT_TYPES_H_
#define MITTO_STYLE_STYLE_ALIGNMENT_TYPES_H_

#include "mitto/style/computed_style_constants.h"

namespace mitto {

// align-content and justify-content.
class StyleContentAlignmentData {
 public:
  constexpr StyleContentAlignmentData(
      ContentPosition position,
      ContentDistributionType distribution,
      OverflowAlignment overflow = OverflowAlignment::kDefault)
      : position_(position), distribution_(distribution), overflow_(overflow) {}

  constexpr bool operator==(const StyleContentAlignmentData&) const = default;

  ContentPosition GetComputedPosition() const { return position_; }
  // What layout goes by, as flex-start and flex-end are the flow's sides.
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

// align-items, align-self, justify-items and justify-self.
class StyleSelfAlignmentData {
 public:
  // Where `is_legacy`, the value is one of `legacy` and a side or the center.
  constexpr StyleSelfAlignmentData(ItemPosition position,
                                   OverflowAlignment overflow,
                                   bool is_legacy = false)
      : position_(position), overflow_(overflow), is_legacy_(is_legacy) {}

  constexpr bool operator==(const StyleSelfAlignmentData&) const = default;

  ItemPosition GetComputedPosition() const { return position_; }
  // What layout goes by, as flex-start and flex-end are the flow's sides.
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
  OverflowAlignment Overflow() const { return overflow_; }
  bool IsLegacy() const { return is_legacy_; }

 private:
  ItemPosition position_;
  OverflowAlignment overflow_;
  bool is_legacy_;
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

#endif  // MITTO_STYLE_STYLE_ALIGNMENT_TYPES_H_
