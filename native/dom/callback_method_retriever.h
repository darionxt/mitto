// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/bindings/callback_method_retriever.h

#ifndef MITTO_DOM_CALLBACK_METHOD_RETRIEVER_H_
#define MITTO_DOM_CALLBACK_METHOD_RETRIEVER_H_

#include <string>
#include <string_view>
#include <vector>

#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// What a definition reads off the class that a page registers, as
// customElements.define() and registerPaint() do. Each runs the page's getters
// in the current context and returns false once it threw.

// `object`[`property`], into `value`.
bool GetClassProperty(v8::Isolate* isolate,
                      v8::Local<v8::Object> object,
                      std::string_view property,
                      v8::Local<v8::Value>* value,
                      bindings::ExceptionState& exception_state);

// CallbackMethodRetriever::GetPrototypeObject(): the prototype of
// `constructor`, which must be an object.
bool GetPrototypeObject(v8::Isolate* isolate,
                        v8::Local<v8::Function> constructor,
                        v8::Local<v8::Object>* prototype,
                        bindings::ExceptionState& exception_state);

// CallbackMethodRetriever::GetFunctionOrUndefined(): `property` of
// `prototype`, which must be a function or undefined, which leaves `method`
// empty.
bool GetMethodOrUndefined(v8::Isolate* isolate,
                          v8::Local<v8::Object> prototype,
                          std::string_view property,
                          v8::Local<v8::Function>* method,
                          bindings::ExceptionState& exception_state);

// CallbackMethodRetriever::GetFunctionOrThrow(): the same, which must be
// there.
bool GetMethodOrThrow(v8::Isolate* isolate,
                      v8::Local<v8::Object> prototype,
                      std::string_view property,
                      v8::Local<v8::Function>* method,
                      bindings::ExceptionState& exception_state);

// `value` as a sequence<DOMString>.
bool ToStringSequence(v8::Isolate* isolate,
                      v8::Local<v8::Value> value,
                      std::vector<std::u16string>* strings,
                      bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_CALLBACK_METHOD_RETRIEVER_H_
