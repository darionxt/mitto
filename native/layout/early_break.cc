// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/early_break.h"

namespace mitto {

EarlyBreak::EarlyBreak(BlockNode block,
                       BreakAppeal break_appeal,
                       const EarlyBreak* break_inside_child)
    : box_(block.GetLayoutBox()),
      break_inside_child_(break_inside_child),
      type_(kBlock),
      break_appeal_(break_appeal) {}

EarlyBreak::EarlyBreak(int line_number, BreakAppeal break_appeal)
    : line_number_(line_number), type_(kLine), break_appeal_(break_appeal) {}

}  // namespace mitto
