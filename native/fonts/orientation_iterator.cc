// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/orientation_iterator.cc

#include "mitto/fonts/orientation_iterator.h"

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/character.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::fonts {

namespace {

// UAX #29 rule GB9 keeps Extend and ZWJ in the preceding grapheme cluster, and
// rule GB11 keeps a pictograph that a ZWJ joins to a preceding pictograph:
// \p{Extended_Pictographic} Extend* ZWJ x \p{Extended_Pictographic}.
// Chrome's EmojiZWJVerticalOrientation, which this follows, is on.
bool ExtendsGraphemeCluster(UChar32 character,
                            UChar32 cluster_base,
                            bool after_zwj) {
  if (IsGraphemeExtended(character)) {
    return true;
  }
  if (character == kZeroWidthJoiner) {
    return true;
  }
  return after_zwj && IsExtendedPictographic(character) &&
         IsExtendedPictographic(cluster_base);
}

}  // namespace

OrientationIterator::OrientationIterator(std::u16string_view buffer,
                                         FontOrientation run_orientation)
    : buffer_(buffer), at_end_(buffer.empty()) {
  // There's not much point in segmenting by IsUprightInMixedVertical if the
  // text orientation is not "mixed".
  DCHECK_EQ(run_orientation, FontOrientation::kVerticalMixed);
}

bool OrientationIterator::Consume(uint32_t* orientation_limit,
                                  RenderOrientation* render_orientation) {
  if (at_end_) {
    return false;
  }

  const uint32_t size = base::checked_cast<uint32_t>(buffer_.size());
  RenderOrientation current_render_orientation = kOrientationInvalid;
  UChar32 cluster_base = 0;
  bool after_zwj = false;
  while (offset_ < size) {
    uint32_t next_offset = offset_;
    UChar32 next_u_char32;
    // As UTF16TextIterator, which reads a lone surrogate as U+FFFD.
    U16_NEXT_OR_FFFD(buffer_, next_offset, size, next_u_char32);
    if (current_render_orientation == kOrientationInvalid ||
        !ExtendsGraphemeCluster(next_u_char32, cluster_base, after_zwj)) {
      cluster_base = next_u_char32;
      RenderOrientation previous_render_orientation =
          current_render_orientation;
      current_render_orientation = IsUprightInMixedVertical(next_u_char32)
                                       ? kOrientationKeep
                                       : kOrientationRotateSideways;
      if (previous_render_orientation != current_render_orientation &&
          previous_render_orientation != kOrientationInvalid) {
        *orientation_limit = offset_;
        *render_orientation = previous_render_orientation;
        return true;
      }
    }
    after_zwj = next_u_char32 == kZeroWidthJoiner;
    offset_ = next_offset;
  }
  *orientation_limit = size;
  *render_orientation = current_render_orientation;
  at_end_ = true;
  return true;
}

}  // namespace mitto::fonts
