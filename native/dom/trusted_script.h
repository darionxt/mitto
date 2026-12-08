/*
 * Copyright (C) 2009 Google Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' TrustedScript: a script that a policy made, which converts to
// its string. fromLiteral() is behind TrustedTypesFromLiteral, which is not on
// for stable, so a page has none.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_script.h
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_script.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_initializer.cc

#ifndef MITTO_DOM_TRUSTED_SCRIPT_H_
#define MITTO_DOM_TRUSTED_SCRIPT_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-callbacks.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class TrustedScript final : public bindings::ScriptWrappable {
 public:
  explicit TrustedScript(std::u16string data);
  ~TrustedScript() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The string it holds, as Blink's toString() gives it.
  const std::u16string& Data() const { return data_; }

  // The members of the interface.
  const std::u16string& ToString() const { return data_; }
  const std::u16string& ToJSON() const { return data_; }

  // Blink's CodeGenerationCheckCallbackInMainThread(), as the Page sets it on
  // each isolate for each dynamic compilation: eval() and Function() of a
  // TrustedScript compile its data, any other object that is not a string
  // goes back as it is, and a string, which V8 asks about only in a context
  // whose policies check eval, goes through Trusted Types
  // (TrustedTypesCodeGenerationCheck() in trusted_types_util.h) and then the
  // context's Content-Security-Policies, which throw V8's EvalError with the
  // context's message if they refuse it.
  static v8::ModifyCodeGenerationFromStringsResult CodeGenerationCheck(
      v8::Local<v8::Context> context,
      v8::Local<v8::Value> source,
      bool is_code_like);

 private:
  const std::u16string data_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TRUSTED_SCRIPT_H_
