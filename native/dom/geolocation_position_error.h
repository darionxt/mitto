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
//
// Geolocation's GeolocationPositionError, which an error callback of
// navigator.geolocation gets.
//
// Upstream: third_party/blink/renderer/core/geolocation/geolocation_position_error.h

#ifndef MITTO_DOM_GEOLOCATION_POSITION_ERROR_H_
#define MITTO_DOM_GEOLOCATION_POSITION_ERROR_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class GeolocationPositionError final : public bindings::ScriptWrappable {
 public:
  // The interface's constants.
  static constexpr uint16_t kPermissionDenied = 1;
  static constexpr uint16_t kTimeout = 3;

  static GeolocationPositionError* Create(uint16_t code,
                                          const std::u16string& message);

  GeolocationPositionError(uint16_t code, const std::u16string& message);
  ~GeolocationPositionError() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  uint16_t Code() const { return code_; }
  std::u16string Message() const { return message_; }

 private:
  const uint16_t code_;
  const std::u16string message_;
};

}  // namespace mitto

#endif  // MITTO_DOM_GEOLOCATION_POSITION_ERROR_H_
