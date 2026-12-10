// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2012 Intel Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/visibility_state_entry.h"

#include <utility>

#include "mitto/bindings/v8_visibility_state_entry.h"

namespace mitto {

VisibilityStateEntry::VisibilityStateEntry(std::u16string name,
                                           double start_time,
                                           uint64_t navigation_id)
    : PerformanceEntry(std::move(name), start_time, start_time, navigation_id) {
}

VisibilityStateEntry::~VisibilityStateEntry() = default;

const bindings::WrapperTypeInfo* VisibilityStateEntry::GetWrapperTypeInfo()
    const {
  return &bindings::V8VisibilityStateEntry::kWrapperTypeInfo;
}

PerformanceEntry::Kind VisibilityStateEntry::GetKind() const {
  return kVisibilityState;
}

std::u16string_view VisibilityStateEntry::TypeName() const {
  return u"visibility-state";
}

}  // namespace mitto
