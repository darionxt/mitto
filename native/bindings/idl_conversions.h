// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2017 Google Inc. All rights reserved.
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
// Web IDL's conversions of JavaScript values, from the types of
// idl_type_info.h, as Chrome's bindings convert them: what a Known Gap does
// with its arguments before it gives its default. The page's own code runs as
// it runs in Chrome, such as a dictionary's getters, a sequence's iterator,
// valueOf() and toString(), and each failure throws Chrome's error with
// Chrome's message.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_impl.h
// Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_impl.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.cc
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/interface.py
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/union.py
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/dictionary.py

#ifndef MITTO_BINDINGS_IDL_CONVERSIONS_H_
#define MITTO_BINDINGS_IDL_CONVERSIONS_H_

#include <vector>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/idl_type_info.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto::bindings {

// Converts `value` to `type`. Returns the converted value as a page would
// read it back, such as a number in the type's range, a string, a frozen
// array of converted items, or for a dictionary an object with a null
// prototype that holds the members that were present, converted; or an empty
// value if the conversion threw. `argument_index` is the argument's index
// from 0, for the messages that name it, or -1 for a value that is not an
// argument, such as an attribute's.
v8::MaybeLocal<v8::Value> ConvertToIdl(v8::Isolate* isolate,
                                       const IdlTypeInfo& type,
                                       v8::Local<v8::Value> value,
                                       int argument_index,
                                       ExceptionState& exception_state);

// Whether `string` is one of the values of the enumeration `type`.
bool IsEnumerationValue(v8::Isolate* isolate,
                        const IdlTypeInfo& type,
                        v8::Local<v8::String> string);

// Chooses the overload of `operation` that the call's arguments select, as
// Web IDL's overload resolution does, checks the number of arguments, and
// converts each argument in turn into `converted`. Returns the overload, or
// null if anything threw.
const OverloadInfo* ConvertArguments(
    const v8::FunctionCallbackInfo<v8::Value>& info,
    const OperationInfo& operation,
    std::vector<v8::Local<v8::Value>>& converted,
    ExceptionState& exception_state);

// The two halves of ConvertArguments(), for a caller that does something in
// between, as bind_gen's overload dispatcher chooses an overload before the
// overload's own function checks the receiver. ChooseOverload() returns the
// overload that the call's arguments select, after the tests of the
// distinguishing argument, or null if none does or a test threw.
// ConvertOverloadArguments() converts the arguments for it, and returns false
// if one threw.
const OverloadInfo* ChooseOverload(
    const v8::FunctionCallbackInfo<v8::Value>& info,
    const OperationInfo& operation,
    ExceptionState& exception_state);
bool ConvertOverloadArguments(const v8::FunctionCallbackInfo<v8::Value>& info,
                              const OverloadInfo& overload,
                              std::vector<v8::Local<v8::Value>>& converted,
                              ExceptionState& exception_state);

// Whether the IDL declares more than one overload of `operation`, for which
// bind_gen writes an overload dispatcher, however many of them the page's
// feature set has, such as NavigatorLogin.setStatus() with one behind
// FedCmLightweightMode.
bool HasOverloads(const OperationInfo& operation);

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_IDL_CONVERSIONS_H_
