// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/bindings/callback_method_retriever.cc

#include "mitto/dom/callback_method_retriever.h"

#include <utility>

#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

bool GetClassProperty(v8::Isolate* isolate,
                      v8::Local<v8::Object> object,
                      std::string_view property,
                      v8::Local<v8::Value>* value,
                      bindings::ExceptionState& exception_state) {
  bindings::TryRethrowScope rethrow(isolate, exception_state);
  return object
      ->Get(isolate->GetCurrentContext(),
            bindings::ToV8StringFromUtf8(isolate, property))
      .ToLocal(value);
}

bool GetPrototypeObject(v8::Isolate* isolate,
                        v8::Local<v8::Function> constructor,
                        v8::Local<v8::Object>* prototype,
                        bindings::ExceptionState& exception_state) {
  v8::Local<v8::Value> value;
  if (!GetClassProperty(isolate, constructor, "prototype", &value,
                        exception_state)) {
    return false;
  }
  if (!value->IsObject()) {
    exception_state.ThrowTypeError("constructor prototype is not an object");
    return false;
  }
  *prototype = value.As<v8::Object>();
  return true;
}

bool GetMethodOrUndefined(v8::Isolate* isolate,
                          v8::Local<v8::Object> prototype,
                          std::string_view property,
                          v8::Local<v8::Function>* method,
                          bindings::ExceptionState& exception_state) {
  v8::Local<v8::Value> value;
  if (!GetClassProperty(isolate, prototype, property, &value,
                        exception_state)) {
    return false;
  }
  if (value->IsUndefined()) {
    return true;
  }
  if (!value->IsFunction()) {
    exception_state.ThrowTypeError(
        base::StrCat({"\"", property, "\" is not a function"}));
    return false;
  }
  *method = value.As<v8::Function>();
  return true;
}

bool GetMethodOrThrow(v8::Isolate* isolate,
                      v8::Local<v8::Object> prototype,
                      std::string_view property,
                      v8::Local<v8::Function>* method,
                      bindings::ExceptionState& exception_state) {
  if (!GetMethodOrUndefined(isolate, prototype, property, method,
                            exception_state)) {
    return false;
  }
  if (method->IsEmpty()) {
    exception_state.ThrowTypeError(
        base::StrCat({"Property \"", property, "\" doesn't exist"}));
    return false;
  }
  return true;
}

bool ToStringSequence(v8::Isolate* isolate,
                      v8::Local<v8::Value> value,
                      std::vector<std::u16string>* strings,
                      bindings::ExceptionState& exception_state) {
  bool converted = true;
  const bool iterated = bindings::IterateSequence(
      isolate, value, exception_state,
      bindings::SequenceCapacity(bindings::IdlTypeKind::kDOMString, false),
      [&](v8::Local<v8::Value> item) {
        std::u16string string;
        bindings::TryRethrowScope rethrow(isolate, exception_state);
        if (!bindings::FromV8String(isolate, item, &string)) {
          converted = false;
          return false;
        }
        strings->push_back(std::move(string));
        return true;
      });
  return iterated && converted && !exception_state.HadException();
}

}  // namespace mitto
