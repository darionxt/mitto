// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A writing mode with a direction: which side of a box its lines and its blocks
// start at.
//
// Upstream: third_party/blink/renderer/platform/text/writing_direction_mode.h
// Upstream: third_party/blink/renderer/platform/text/writing_direction_mode.cc

#ifndef MITTO_STYLE_WRITING_DIRECTION_MODE_H_
#define MITTO_STYLE_WRITING_DIRECTION_MODE_H_

#include "base/check.h"
#include "mitto/geometry/logical_direction.h"
#include "mitto/geometry/physical_direction.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

// This class packs |WritingMode| and |TextDirection|, two enums that are often
// used and passed around together, into the size of the minimum memory align.
class WritingDirectionMode {
 public:
  WritingDirectionMode(WritingMode writing_mode, TextDirection direction)
      : writing_mode_(writing_mode), direction_(direction) {}

  //
  // Inline direction functions.
  //
  TextDirection Direction() const { return direction_; }
  void SetDirection(TextDirection direction) { direction_ = direction; }

  bool IsLtr() const { return mitto::IsLtr(direction_); }
  bool IsRtl() const { return !IsLtr(); }

  //
  // Block direction functions.
  //
  WritingMode GetWritingMode() const { return writing_mode_; }
  void SetWritingMode(WritingMode writing_mode) {
    writing_mode_ = writing_mode;
  }

  bool IsHorizontal() const { return IsHorizontalWritingMode(writing_mode_); }

  // Block progression increases in the opposite direction to normal; modes
  // vertical-rl.
  bool IsFlippedBlocks() const {
    return IsFlippedBlocksWritingMode(writing_mode_);
  }

  bool IsFlippedInlines() const {
    return IsRtl() ^ (writing_mode_ == WritingMode::kSidewaysLr);
  }

  // Bottom of the line occurs earlier in the block; modes vertical-lr.
  bool IsFlippedLines() const {
    return IsFlippedLinesWritingMode(writing_mode_);
  }

  // Returns whether x/y is flipped.
  bool IsFlippedX() const;
  bool IsFlippedY() const;

  //
  // Functions for both inline and block directions.
  //
  bool IsHorizontalLtr() const { return IsHorizontal() && IsLtr(); }

  // Returns a physical direction corresponding to a logical direction.
  PhysicalDirection InlineStart() const;
  PhysicalDirection InlineEnd() const;
  PhysicalDirection BlockStart() const;
  PhysicalDirection BlockEnd() const;
  PhysicalDirection LineOver() const;
  PhysicalDirection LineUnder() const;

  // Returns a logical direction corresponding to a physical direction.
  LogicalDirection Top() const;
  LogicalDirection Right() const;
  LogicalDirection Left() const;
  LogicalDirection Bottom() const;

  bool operator==(const WritingDirectionMode& other) const {
    return writing_mode_ == other.writing_mode_ &&
           direction_ == other.direction_;
  }

 private:
  WritingMode writing_mode_;
  TextDirection direction_;
};

inline bool WritingDirectionMode::IsFlippedX() const {
  if (IsHorizontal())
    return IsRtl();
  return IsFlippedBlocks();
}

inline bool WritingDirectionMode::IsFlippedY() const {
  if (IsHorizontal()) {
    DCHECK(!IsFlippedBlocks());
    return false;
  }
  return IsFlippedInlines();
}

}  // namespace mitto

#endif  // MITTO_STYLE_WRITING_DIRECTION_MODE_H_
