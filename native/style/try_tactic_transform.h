// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the tactics of position-try-fallbacks do to a style in all. Every
// sequence of them comes to one of eight transforms, each of which may flip the
// block axis, then may flip the inline axis, and then may flip the start:
// https://drafts.csswg.org/css-anchor-position-1/#typedef-position-try-fallbacks-try-tactic
//
// Upstream: third_party/blink/renderer/core/css/try_tactic_transform.h

#ifndef MITTO_STYLE_TRY_TACTIC_TRANSFORM_H_
#define MITTO_STYLE_TRY_TACTIC_TRANSFORM_H_

#include <utility>

#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

class TryTacticTransform {
 public:
  template <typename T>
  struct LogicalSides {
    T inline_start;
    T inline_end;
    T block_start;
    T block_end;
  };

  // How many transforms there are beside the one that changes nothing.
  static constexpr unsigned kCount = 7;

  TryTacticTransform() = default;
  TryTacticTransform(const PositionTryFallback::Tactics& tactics,
                     WritingMode writing_mode) {
    for (const TryTactic tactic : tactics) {
      FlipTactic(tactic, writing_mode);
    }
  }

  bool operator==(const TryTacticTransform&) const = default;

  // Where each side goes.
  template <typename T>
  LogicalSides<T> Transform(LogicalSides<T> sides) const {
    if (FlippedStart()) {
      std::swap(sides.block_start, sides.inline_start);
      std::swap(sides.block_end, sides.inline_end);
    }
    if (FlippedBlock()) {
      std::swap(sides.block_start, sides.block_end);
    }
    if (FlippedInline()) {
      std::swap(sides.inline_start, sides.inline_end);
    }
    return sides;
  }

  template <typename T>
  LogicalToPhysical<T> Transform(LogicalSides<T> sides,
                                 WritingDirectionMode writing_direction) const {
    const LogicalSides<T> transformed = Transform(sides);
    return LogicalToPhysical<T>(writing_direction, transformed.inline_start,
                                transformed.inline_end, transformed.block_start,
                                transformed.block_end);
  }

  // The transform that undoes this one, which is this one again unless it
  // flips the start and one axis.
  TryTacticTransform Inverse() const {
    if (bits_ == (kBlock | kStart)) {
      return TryTacticTransform(kInline | kStart);
    }
    if (bits_ == (kInline | kStart)) {
      return TryTacticTransform(kBlock | kStart);
    }
    return *this;
  }

  bool IsIdentity() const { return !bits_; }
  bool FlippedBlock() const { return bits_ & kBlock; }
  bool FlippedInline() const { return bits_ & kInline; }
  bool FlippedStart() const { return bits_ & kStart; }

  // From 0, for the transform that changes nothing, to kCount.
  unsigned Index() const { return bits_; }

 private:
  enum Mask : unsigned {
    kBlock = 0b001,
    kInline = 0b010,
    kStart = 0b100,
  };

  explicit TryTacticTransform(unsigned bits) : bits_(bits) {}

  void FlipTactic(TryTactic tactic, WritingMode writing_mode) {
    switch (tactic) {
      case TryTactic::kNone:
        break;
      case TryTactic::kFlipBlock:
        FlipBlock();
        break;
      case TryTactic::kFlipInline:
        FlipInline();
        break;
      case TryTactic::kFlipStart:
        FlipStart();
        break;
      case TryTactic::kFlipX:
        IsHorizontalWritingMode(writing_mode) ? FlipInline() : FlipBlock();
        break;
      case TryTactic::kFlipY:
        IsHorizontalWritingMode(writing_mode) ? FlipBlock() : FlipInline();
        break;
    }
  }

  // A flip after flip-start is one of the other axis before it.
  void FlipBlock() { bits_ ^= FlippedStart() ? kInline : kBlock; }
  void FlipInline() { bits_ ^= FlippedStart() ? kBlock : kInline; }
  void FlipStart() { bits_ ^= kStart; }

  unsigned bits_ = 0;
};

}  // namespace mitto

#endif  // MITTO_STYLE_TRY_TACTIC_TRANSFORM_H_
