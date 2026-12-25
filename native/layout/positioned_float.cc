// Copyright 2017 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/positioned_float.h"

#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/physical_fragment.h"

namespace mitto {

void PositionedFloat::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(layout_result);
  visitor->Trace(break_before_token);
}

const BlockBreakToken* PositionedFloat::BreakToken() const {
  if (break_before_token) {
    return break_before_token.Get();
  }
  return To<BlockBreakToken>(
      layout_result->GetPhysicalFragment().GetBreakToken());
}

}  // namespace mitto
