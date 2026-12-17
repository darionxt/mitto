// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The size of a replaced element.
//
// Upstream: third_party/blink/renderer/core/layout/length_utils.h
// Upstream: third_party/blink/renderer/core/layout/length_utils.cc

#ifndef MITTO_LAYOUT_REPLACED_SIZE_UTILS_H_
#define MITTO_LAYOUT_REPLACED_SIZE_UTILS_H_

#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"

namespace mitto {

class BlockNode;
class ConstraintSpace;

// Flex layout is interested in ignoring lengths in a particular axis. This
// enum is used to control this behaviour.
enum class ReplacedSizeMode {
  kNormal,
  kIgnoreInlineLengths,  // Used for determining the min/max content size.
  kIgnoreBlockLengths    // Used for determining the "intrinsic" block-size.
};

// The border box of a replaced element. It is as if it had no content: what an
// image or a canvas would give is not taken into account yet, so that a size
// that the style leaves open comes to the borders and the padding.
LogicalSize ComputeReplacedSize(const BlockNode&,
                                const ConstraintSpace&,
                                const BoxStrut& border_padding,
                                ReplacedSizeMode = ReplacedSizeMode::kNormal);

}  // namespace mitto

#endif  // MITTO_LAYOUT_REPLACED_SIZE_UTILS_H_
