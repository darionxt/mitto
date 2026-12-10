// Copyright (C) 2009 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2017 Google Inc. All rights reserved.
// Copyright (C) 2012 Ericsson AB. All rights reserved.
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
// Puts the context of a binding call in front of the message of an error that
// leaves it, as Chrome does: "Failed to execute 'x' on 'Y': ", "Failed to
// construct 'Y': " and the like, and for each dictionary being converted,
// "Failed to read the 'm' property from 'D': ".
//
// Chrome does this in V8's exception propagation callback, which V8 calls when
// an error is thrown directly in a call of a function template, with the
// template's interface name, name and kind of call. So an error that V8 throws
// during the call, such as converting a Symbol to a string, gets the context
// too, and one that a page's own function throws does not.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_initializer.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.cc

#ifndef MITTO_BINDINGS_EXCEPTION_CONTEXT_H_
#define MITTO_BINDINGS_EXCEPTION_CONTEXT_H_

#include <string_view>

#include "base/memory/raw_ptr.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-forward.h"

namespace mitto::bindings {

class PerIsolateData;

// Makes the isolate put the context in front of errors from binding calls.
void SetUpExceptionContext(v8::Isolate* isolate);

// Blink's ApplyContextToException(): puts the context in front of the message
// of `exception`, in a DOMException's message and in any other object's own
// `message` property, as Blink's generated callback functions do for what the
// conversion of a callback's result throws, "Failed to execute 'invoke' on
// 'CreateHTMLCallback': ".
void ApplyContextToException(v8::Isolate* isolate,
                             v8::Local<v8::Object> exception,
                             v8::ExceptionContext context_type,
                             std::string_view class_name,
                             std::string_view property_name);

// While one exists, an error that leaves a binding call gets the context of a
// member of the dictionary that the call is converting, as Blink's
// DictionaryConversionContext gives it.
class DictionaryConversionScope {
 public:
  DictionaryConversionScope(v8::Isolate* isolate,
                            std::string_view dictionary_name);
  DictionaryConversionScope(const DictionaryConversionScope&) = delete;
  DictionaryConversionScope& operator=(const DictionaryConversionScope&) =
      delete;
  ~DictionaryConversionScope();

  // The member that the conversion reads now.
  void SetCurrentPropertyName(std::string_view property_name);

 private:
  const raw_ptr<PerIsolateData> data_;
};

// While one exists, an error that leaves a binding call keeps its message as it
// is, as Blink's OmitExceptionContextInformation does where a call throws a
// value that a page gave, such as AbortSignal.throwIfAborted()'s reason.
class OmitExceptionContextScope {
 public:
  explicit OmitExceptionContextScope(v8::Isolate* isolate);
  OmitExceptionContextScope(const OmitExceptionContextScope&) = delete;
  OmitExceptionContextScope& operator=(const OmitExceptionContextScope&) =
      delete;
  ~OmitExceptionContextScope();

 private:
  const raw_ptr<PerIsolateData> data_;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_EXCEPTION_CONTEXT_H_
