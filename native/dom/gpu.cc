// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/gpu.h"

#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/v8_gpu.h"

namespace mitto {

// static
bindings::ScriptWrappable* GPU::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<GPU>(info,
                                        bindings::V8GPU::kWrapperTypeInfo);
}

GPU::GPU() = default;
GPU::~GPU() = default;

const bindings::WrapperTypeInfo* GPU::GetWrapperTypeInfo() const {
  return &bindings::V8GPU::kWrapperTypeInfo;
}

std::u16string GPU::GetPreferredCanvasFormat() const {
  return u"bgra8unorm";
}

}  // namespace mitto
