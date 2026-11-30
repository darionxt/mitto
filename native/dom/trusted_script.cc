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
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_script.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_initializer.cc

#include "mitto/dom/trusted_script.h"

#include <utility>

#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_trusted_script.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

TrustedScript::TrustedScript(std::u16string data) : data_(std::move(data)) {}

TrustedScript::~TrustedScript() = default;

const bindings::WrapperTypeInfo* TrustedScript::GetWrapperTypeInfo() const {
  return &bindings::V8TrustedScript::kWrapperTypeInfo;
}

// static
v8::ModifyCodeGenerationFromStringsResult TrustedScript::CodeGenerationCheck(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> source,
    bool is_code_like) {
  // TrustedTypesUseCodeLike is not on for stable, so V8 marks no object
  // code-like and `is_code_like` changes nothing.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (TrustedScript* const script =
          bindings::V8TrustedScript::ToWrappable(isolate, source)) {
    return {true, bindings::ToV8String(isolate, script->Data())};
  }
  // A string, which only a context that forbids code from strings asks
  // about, and which no Page has, compiles as it is, and any other object
  // goes back to eval() unchanged.
  if (source->IsString()) {
    return {true, source.As<v8::String>()};
  }
  return {true, v8::MaybeLocal<v8::String>()};
}

}  // namespace mitto
