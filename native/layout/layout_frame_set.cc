// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_frame_set.h"

#include "mitto/dom/html_frame_set_element.h"

namespace mitto {

LayoutFrameSet::LayoutFrameSet(HTMLFrameSetElement* element)
    : LayoutBlock(element) {}

const char* LayoutFrameSet::GetName() const {
  return "LayoutFrameSet";
}

bool LayoutFrameSet::IsFrameSet() const {
  return true;
}

bool LayoutFrameSet::IsChildAllowed(LayoutObject* child,
                                    const ComputedStyle&) const {
  return child->IsFrame() || child->IsFrameSet();
}

}  // namespace mitto
