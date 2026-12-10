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
//
// Media Capture and Streams' MediaDeviceInfo: an entry of enumerateDevices(),
// which a page with no permission to capture gets with an empty ID, group and
// label.
//
// Upstream: third_party/blink/renderer/modules/mediastream/media_device_info.cc

#ifndef MITTO_DOM_MEDIA_DEVICE_INFO_H_
#define MITTO_DOM_MEDIA_DEVICE_INFO_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

class MediaDeviceInfo : public bindings::ScriptWrappable {
 public:
  // An entry of `kind`, "audioinput", "videoinput" or "audiooutput", with an
  // empty ID, group and label: an InputDeviceInfo for the two that record.
  static MediaDeviceInfo* Create(const std::u16string& kind);

  explicit MediaDeviceInfo(const std::u16string& kind);
  ~MediaDeviceInfo() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string DeviceId() const { return std::u16string(); }
  std::u16string Kind() const { return kind_; }
  std::u16string Label() const { return std::u16string(); }
  std::u16string GroupId() const { return std::u16string(); }
  v8::Local<v8::Object> ToJSONForBinding() const;

 private:
  const std::u16string kind_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_DEVICE_INFO_H_
