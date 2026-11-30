// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_script_url.cc

#include "mitto/dom/trusted_script_url.h"

#include <utility>

#include "mitto/bindings/v8_trusted_script_url.h"

namespace mitto {

TrustedScriptURL::TrustedScriptURL(std::u16string data)
    : data_(std::move(data)) {}

TrustedScriptURL::~TrustedScriptURL() = default;

const bindings::WrapperTypeInfo* TrustedScriptURL::GetWrapperTypeInfo() const {
  return &bindings::V8TrustedScriptURL::kWrapperTypeInfo;
}

}  // namespace mitto
