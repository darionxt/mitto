// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2008 Apple Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/network_information.h"

#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_network_information.h"

namespace mitto {

// static
NetworkInformation* NetworkInformation::Create(
    const PageConnection& connection,
    const std::string& effective_type) {
  return bindings::MakeGarbageCollected<NetworkInformation>(connection,
                                                            effective_type);
}

NetworkInformation::NetworkInformation(const PageConnection& connection,
                                       const std::string& effective_type)
    : connection_(connection),
      effective_type_(base::UTF8ToUTF16(effective_type)) {}

NetworkInformation::~NetworkInformation() = default;

const bindings::WrapperTypeInfo* NetworkInformation::GetWrapperTypeInfo()
    const {
  return &bindings::V8NetworkInformation::kWrapperTypeInfo;
}

std::u16string NetworkInformation::EffectiveType() const {
  return effective_type_;
}

uint64_t NetworkInformation::Rtt() const {
  return connection_.rtt;
}

double NetworkInformation::Downlink() const {
  return connection_.downlink;
}

bool NetworkInformation::SaveData() const {
  // Chrome's setting that sends Save-Data is off.
  return false;
}

}  // namespace mitto
