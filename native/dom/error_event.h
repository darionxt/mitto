// Copyright (C) 2009 Google Inc. All rights reserved.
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
// The HTML Standard's ErrorEvent, which a window fires for an error that a
// script left uncaught, as Blink's ErrorEvent holds it.
//
// Upstream: third_party/blink/renderer/core/events/error_event.h
// Upstream: third_party/blink/renderer/core/events/error_event.cc

#ifndef MITTO_DOM_ERROR_EVENT_H_
#define MITTO_DOM_ERROR_EVENT_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class ErrorEvent final : public Event {
 public:
  static ErrorEvent* Create(const std::u16string& type,
                            const bindings::ErrorEventInit& init);
  // The error event of an error that a script left uncaught: it does not
  // bubble, and a listener can cancel it, which keeps it from the console.
  // `error` may be empty, for null.
  static ErrorEvent* CreateForScriptError(const std::u16string& message,
                                          const std::u16string& filename,
                                          uint32_t lineno,
                                          uint32_t colno,
                                          v8::Local<v8::Value> error);
  // What a window fires for an error of a script whose errors are muted, a
  // script of another origin fetched without CORS: "Script error.", with no
  // place and a null error, as Blink's CreateSanitizedError() makes it.
  static ErrorEvent* CreateSanitized();

  ErrorEvent(const std::u16string& type, const bindings::ErrorEventInit& init);
  ErrorEvent(const std::u16string& message,
             const std::u16string& filename,
             uint32_t lineno,
             uint32_t colno,
             v8::Local<v8::Value> error);
  ~ErrorEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Message() const { return message_; }
  std::u16string Filename() const { return filename_; }
  uint32_t Lineno() const { return lineno_; }
  uint32_t Colno() const { return colno_; }
  v8::Local<v8::Value> Error() const;

  // Event:
  bool IsErrorEvent() const override;

 private:
  std::u16string message_;
  std::u16string filename_;
  uint32_t lineno_ = 0;
  uint32_t colno_ = 0;
  // Empty for null, as Blink keeps none for an init's error that is null.
  v8::TracedReference<v8::Value> error_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ERROR_EVENT_H_
