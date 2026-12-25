// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/platform/geometry/float_rounded_rect.cc

#include "mitto/geometry/float_rounded_rect.h"

#include <algorithm>

#include "base/check_op.h"

namespace mitto {

void FloatRoundedRect::Radii::Scale(float factor) {
  if (factor == 1) {
    return;
  }
  for (gfx::SizeF* const corner :
       {&top_left, &top_right, &bottom_left, &bottom_right}) {
    corner->Scale(factor);
    // If either radius on a corner becomes zero, reset both radii on that
    // corner.
    if (!corner->width() || !corner->height()) {
      *corner = gfx::SizeF();
    }
  }
}

void FloatRoundedRect::OutsetForShapeMargin(float outset) {
  DCHECK_GE(outset, 0);
  if (outset == 0) {
    return;
  }
  rect_.Outset(outset);
  const gfx::SizeF outset_size(outset, outset);
  radii_.top_left += outset_size;
  radii_.top_right += outset_size;
  radii_.bottom_left += outset_size;
  radii_.bottom_right += outset_size;
}

void FloatRoundedRect::ConstrainRadii() {
  float factor = 1;

  const float horizontal_sum =
      std::max(radii_.top_left.width() + radii_.top_right.width(),
               radii_.bottom_left.width() + radii_.bottom_right.width());
  if (horizontal_sum > rect_.width()) {
    factor = std::min(rect_.width() / horizontal_sum, factor);
  }

  const float vertical_sum =
      std::max(radii_.top_left.height() + radii_.bottom_left.height(),
               radii_.top_right.height() + radii_.bottom_right.height());
  if (vertical_sum > rect_.height()) {
    factor = std::min(rect_.height() / vertical_sum, factor);
  }

  radii_.Scale(factor);
}

}  // namespace mitto
