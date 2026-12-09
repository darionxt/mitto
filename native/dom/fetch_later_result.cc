// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/fetch_later_result.h"

#include "mitto/bindings/v8_fetch_later_result.h"

namespace mitto {

FetchLaterResult::FetchLaterResult() = default;
FetchLaterResult::~FetchLaterResult() = default;

const bindings::WrapperTypeInfo* FetchLaterResult::GetWrapperTypeInfo() const {
  return &bindings::V8FetchLaterResult::kWrapperTypeInfo;
}

}  // namespace mitto
