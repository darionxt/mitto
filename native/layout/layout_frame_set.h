// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of a <frameset>, which has the boxes of frames and of other
// <frameset>s in it and nothing else.
//
// Upstream: third_party/blink/renderer/core/layout/layout_frame_set.h
// Upstream: third_party/blink/renderer/core/layout/layout_frame_set.cc

#ifndef MITTO_LAYOUT_LAYOUT_FRAME_SET_H_
#define MITTO_LAYOUT_LAYOUT_FRAME_SET_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

class ComputedStyle;
class HTMLFrameSetElement;

class LayoutFrameSet final : public LayoutBlock {
 public:
  explicit LayoutFrameSet(HTMLFrameSetElement* element);

  const char* GetName() const override;

  bool IsFrameSet() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
};

template <>
struct DowncastTraits<LayoutFrameSet> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsFrameSet();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_FRAME_SET_H_
