// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What layout makes of a line: how far it reaches above and below its
// baseline, and what its containing block has to know of what is in it.
//
// Upstream: third_party/blink/renderer/core/layout/inline/physical_line_box_fragment.h
// Upstream: third_party/blink/renderer/core/layout/inline/physical_line_box_fragment.cc

#ifndef MITTO_LAYOUT_INLINE_PHYSICAL_LINE_BOX_FRAGMENT_H_
#define MITTO_LAYOUT_INLINE_PHYSICAL_LINE_BOX_FRAGMENT_H_

#include "base/types/pass_key.h"
#include "mitto/fonts/font_height.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/physical_fragment.h"

namespace mitto {

class LineBoxFragmentBuilder;

class PhysicalLineBoxFragment final : public PhysicalFragment {
 public:
  enum LineBoxType {
    kNormalLineBox,
    // This is an "empty" line box, or "certain zero-height line boxes":
    // https://drafts.csswg.org/css2/visuren.html#phantom-line-box
    // that are ignored for margin collapsing and for other purposes.
    // https://drafts.csswg.org/css2/box.html#collapsing-margins
    kEmptyLineBox,
    // The line of a ruby annotation, which only a FragmentItem is.
    kRubyLineBox,
  };

  static const PhysicalLineBoxFragment* Create(LineBoxFragmentBuilder* builder);

  PhysicalLineBoxFragment(base::PassKey<PhysicalLineBoxFragment>,
                          LineBoxFragmentBuilder* builder);
  ~PhysicalLineBoxFragment();

  LineBoxType GetLineBoxType() const {
    return static_cast<LineBoxType>(sub_type_);
  }
  bool IsEmptyLineBox() const { return GetLineBoxType() == kEmptyLineBox; }

  const FontHeight& Metrics() const { return metrics_; }

  // The base direction of this line. Also known as the paragraph direction.
  // This may be different from the direction of the container box when
  // first-line style is used, or when 'unicode-bidi: plaintext' is used.
  TextDirection BaseDirection() const { return base_direction_; }

  // True if there's hanging (e.g., preserved trailing spaces) in this line.
  bool HasHanging() const { return has_hanging_; }

  // Whether the line is only there for a float or a block that is resumed after
  // a break, while the text goes on somewhere else.
  bool IsLineForParallelFlow() const { return is_line_for_parallel_flow_; }

 private:
  const FontHeight metrics_;
  const TextDirection base_direction_;
  const bool has_hanging_;
  const bool is_line_for_parallel_flow_;
};

template <>
struct DowncastTraits<PhysicalLineBoxFragment> {
  static bool AllowFrom(const PhysicalFragment& fragment) {
    return fragment.IsLineBox();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_PHYSICAL_LINE_BOX_FRAGMENT_H_
