// Copyright (C) 2013 Google Inc. All rights reserved.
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
//
// The Encoding Standard's TextEncoder, as Blink's: UTF-8 alone, with U+FFFD
// for a lone surrogate, which the bindings' conversion to a USVString gives.
//
// Upstream: third_party/blink/renderer/modules/encoding/text_encoder.h
// Upstream: third_party/blink/renderer/modules/encoding/text_encoder.cc

#ifndef MITTO_DOM_TEXT_ENCODER_H_
#define MITTO_DOM_TEXT_ENCODER_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-typed-array.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class TextEncoder final : public bindings::ScriptWrappable {
 public:
  static TextEncoder* Create(bindings::ExceptionState& exception_state);

  TextEncoder();
  ~TextEncoder() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string Encoding() const;
  v8::Local<v8::Uint8Array> Encode(const std::u16string& input,
                                   bindings::ExceptionState& exception_state);
  // A TextEncoderEncodeIntoResult: how many code units of `source` it read,
  // and how many bytes it wrote into `destination`.
  v8::Local<v8::Object> EncodeInto(const std::u16string& source,
                                   v8::Local<v8::Uint8Array> destination);
};

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_ENCODER_H_
