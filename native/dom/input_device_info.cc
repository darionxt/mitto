// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/input_device_info.h"

#include "mitto/bindings/v8_input_device_info.h"

namespace mitto {

InputDeviceInfo::InputDeviceInfo(const std::u16string& kind)
    : MediaDeviceInfo(kind) {}

InputDeviceInfo::~InputDeviceInfo() = default;

const bindings::WrapperTypeInfo* InputDeviceInfo::GetWrapperTypeInfo() const {
  return &bindings::V8InputDeviceInfo::kWrapperTypeInfo;
}

}  // namespace mitto
