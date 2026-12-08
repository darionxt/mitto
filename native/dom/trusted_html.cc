// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_html.cc

#include "mitto/dom/trusted_html.h"

#include <utility>

#include "mitto/bindings/v8_trusted_html.h"

namespace mitto {

TrustedHTML::TrustedHTML(std::u16string data) : data_(std::move(data)) {}

TrustedHTML::~TrustedHTML() = default;

const bindings::WrapperTypeInfo* TrustedHTML::GetWrapperTypeInfo() const {
  return &bindings::V8TrustedHTML::kWrapperTypeInfo;
}

}  // namespace mitto
