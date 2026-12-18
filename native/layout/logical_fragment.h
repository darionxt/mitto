// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A fragment as its container sees it, in the container's writing mode.
//
// Upstream: third_party/blink/renderer/core/layout/logical_fragment.h

#ifndef MITTO_LAYOUT_LOGICAL_FRAGMENT_H_
#define MITTO_LAYOUT_LOGICAL_FRAGMENT_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class LogicalFragment {
  CPPGC_STACK_ALLOCATED();

 public:
  LogicalFragment(WritingDirectionMode writing_direction,
                  const PhysicalFragment& physical_fragment)
      : physical_fragment_(physical_fragment),
        writing_direction_(writing_direction) {}

  // Returns the border-box size.
  LayoutUnit InlineSize() const {
    return writing_direction_.IsHorizontal() ? physical_fragment_.Size().width
                                             : physical_fragment_.Size().height;
  }
  LayoutUnit BlockSize() const {
    return writing_direction_.IsHorizontal() ? physical_fragment_.Size().height
                                             : physical_fragment_.Size().width;
  }
  LogicalSize Size() const {
    return ToLogicalSize(physical_fragment_.Size(),
                         writing_direction_.GetWritingMode());
  }
  WritingDirectionMode GetWritingDirection() const {
    return writing_direction_;
  }

 protected:
  const PhysicalFragment& physical_fragment_;
  const WritingDirectionMode writing_direction_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LOGICAL_FRAGMENT_H_
