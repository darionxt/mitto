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

#include <string>
#include <utility>

#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_trusted_script.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/trusted_types_util.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

bool ContentSecurityPolicyCodeGenerationCheck(v8::Local<v8::Context> context,
                                              v8::Local<v8::String> source) {
  // Note this callback is only triggered for contexts which have eval
  // disabled.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExecutionContext* const execution_context =
      ExecutionContext::From(isolate, context);
  std::u16string text;
  if (!execution_context || !bindings::FromV8String(isolate, source, &text)) {
    return false;
  }
  const v8::Context::Scope scope(context);
  return execution_context->GetContentSecurityPolicy()->AllowEval(
      ContentSecurityPolicy::ReportingDisposition::kReport,
      ContentSecurityPolicy::ExceptionStatus::kWillThrowException, text);
}

}  // namespace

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
  //
  // With Trusted Types, we always run the TT check first because of
  // reporting, and because a default policy might want to stringify or modify
  // the original source. When TT enforcement is disabled, codegen is always
  // allowed, and we just use the check to stringify any trusted type source.
  auto [codegen_allowed_by_tt, stringified_source] =
      TrustedTypesCodeGenerationCheck(context, source);
  if (!codegen_allowed_by_tt) {
    return {false, v8::MaybeLocal<v8::String>()};
  }
  if (stringified_source.IsEmpty()) {
    return {true, v8::MaybeLocal<v8::String>()};
  }
  if (!ContentSecurityPolicyCodeGenerationCheck(
          context, stringified_source.ToLocalChecked())) {
    return {false, v8::MaybeLocal<v8::String>()};
  }
  return {true, stringified_source};
}

}  // namespace mitto
