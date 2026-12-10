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
// The messages of the errors that the bindings throw, as Chrome words them.
//
// Upstream: third_party/blink/renderer/platform/bindings/exception_messages.h
// Upstream: third_party/blink/renderer/platform/bindings/exception_messages.cc

#ifndef MITTO_BINDINGS_EXCEPTION_MESSAGES_H_
#define MITTO_BINDINGS_EXCEPTION_MESSAGES_H_

#include <string>
#include <string_view>

#include "v8/include/v8-exception.h"

namespace mitto::bindings {

class ExceptionMessages {
 public:
  ExceptionMessages() = delete;

  // Puts `message` in the context of the call that throws it, such as
  // "Failed to execute 'x' on 'Y': message".
  static std::string AddContextToMessage(v8::ExceptionContext context,
                                         std::string_view class_name,
                                         std::string_view property_name,
                                         std::string_view message);

  static std::string FailedToConvertJSValue(std::string_view type);
  static std::string FailedToConstruct(std::string_view type,
                                       std::string_view detail);
  static std::string FailedToExecute(std::string_view method,
                                     std::string_view type,
                                     std::string_view detail);
  static std::string FailedToGet(std::string_view property,
                                 std::string_view type,
                                 std::string_view detail);
  static std::string FailedToSet(std::string_view property,
                                 std::string_view type,
                                 std::string_view detail);
  static std::string FailedToEnumerate(std::string_view type,
                                       std::string_view detail);
  static std::string FailedToGetIndexed(std::string_view property,
                                        std::string_view type,
                                        std::string_view detail);
  static std::string FailedToSetIndexed(std::string_view property,
                                        std::string_view type,
                                        std::string_view detail);
  static std::string FailedToDeleteIndexed(std::string_view property,
                                           std::string_view type,
                                           std::string_view detail);
  static std::string FailedToGetNamed(std::string_view property,
                                      std::string_view type,
                                      std::string_view detail);
  static std::string FailedToSetNamed(std::string_view property,
                                      std::string_view type,
                                      std::string_view detail);
  static std::string FailedToDeleteNamed(std::string_view property,
                                         std::string_view type,
                                         std::string_view detail);

  static std::string ConstructorCalledAsFunction();
  static std::string ArgumentNotOfType(int argument_index,
                                       std::string_view expected_type);
  static std::string NotEnoughArguments(unsigned expected, unsigned provided);
  static std::string ValueNotOfType(std::string_view expected_type);

  // What a member whose behaviour the Runtime does not have yet throws: a Known
  // Gap, which Chrome has no message for.
  static std::string NotImplemented();
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_EXCEPTION_MESSAGES_H_
