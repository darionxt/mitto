// Copyright (C) 2014 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL GOOGLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/media_device_info.h"

#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_media_device_info.h"
#include "mitto/dom/input_device_info.h"
#include "mitto/dom/script_values.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// static
MediaDeviceInfo* MediaDeviceInfo::Create(const std::u16string& kind) {
  if (kind == u"audiooutput") {
    return bindings::MakeGarbageCollected<MediaDeviceInfo>(kind);
  }
  return bindings::MakeGarbageCollected<InputDeviceInfo>(kind);
}

MediaDeviceInfo::MediaDeviceInfo(const std::u16string& kind) : kind_(kind) {}

MediaDeviceInfo::~MediaDeviceInfo() = default;

const bindings::WrapperTypeInfo* MediaDeviceInfo::GetWrapperTypeInfo() const {
  return &bindings::V8MediaDeviceInfo::kWrapperTypeInfo;
}

// MediaDeviceInfo::toJSONForBinding(): its four attributes, in the IDL's
// order.
v8::Local<v8::Object> MediaDeviceInfo::ToJSONForBinding() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  return PlainObject(isolate,
                     {{"deviceId", bindings::ToV8String(isolate, DeviceId())},
                      {"kind", bindings::ToV8String(isolate, Kind())},
                      {"label", bindings::ToV8String(isolate, Label())},
                      {"groupId", bindings::ToV8String(isolate, GroupId())}});
}

}  // namespace mitto
