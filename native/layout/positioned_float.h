// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A float that is laid out and has its place.
//
// Upstream: third_party/blink/renderer/core/layout/positioned_float.h

#ifndef MITTO_LAYOUT_POSITIONED_FLOAT_H_
#define MITTO_LAYOUT_POSITIONED_FLOAT_H_

#include "mitto/layout/geometry/bfc_offset.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class LayoutResult;

struct PositionedFloat {
  CPPGC_STACK_ALLOCATED();

 public:
  const LayoutResult* layout_result;
  // Where its border box starts.
  BfcOffset bfc_offset;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_POSITIONED_FLOAT_H_
