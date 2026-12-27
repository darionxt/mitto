// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resize_observer_size.h"

#include "mitto/bindings/v8_resize_observer_size.h"

namespace mitto {

ResizeObserverSize::ResizeObserverSize(double inline_size, double block_size)
    : inline_size_(inline_size), block_size_(block_size) {}

ResizeObserverSize::~ResizeObserverSize() = default;

const bindings::WrapperTypeInfo* ResizeObserverSize::GetWrapperTypeInfo()
    const {
  return &bindings::V8ResizeObserverSize::kWrapperTypeInfo;
}

}  // namespace mitto
