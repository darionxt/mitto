// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Google, Inc. ("Google") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY GOOGLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Web Cryptography's Crypto, the window's `crypto`: getRandomValues() and
// randomUUID() from the system's random numbers, as Chrome's renderer takes
// them, and `subtle`, its SubtleCrypto.
//
// Upstream: third_party/blink/renderer/modules/crypto/crypto.h
// Upstream: third_party/blink/renderer/modules/crypto/crypto.cc
// Upstream: third_party/blink/renderer/platform/wtf/uuid.cc

#ifndef MITTO_DOM_CRYPTO_H_
#define MITTO_DOM_CRYPTO_H_

#include <string>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class SubtleCrypto;

class Crypto final : public bindings::ScriptWrappable {
 public:
  static Crypto* Create();

  Crypto();
  ~Crypto() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::ArrayBufferView> GetRandomValues(
      v8::Local<v8::ArrayBufferView> array,
      bindings::ExceptionState& exception_state);
  std::u16string RandomUUID();
  SubtleCrypto* Subtle();

 private:
  cppgc::Member<SubtleCrypto> subtle_crypto_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CRYPTO_H_
