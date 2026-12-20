// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/bindings/observable_array.cc
// Upstream: third_party/blink/renderer/platform/bindings/v8_binding.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/observable_array_exotic_object_handler.h

#include "mitto/bindings/observable_array.h"

#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/memory/stack_allocated.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-proxy.h"
#include "v8/include/v8-template.h"

namespace mitto::bindings {

namespace {

// What a property descriptor says:
// https://tc39.es/ecma262/#sec-topropertydescriptor
struct DescriptorFields {
  STACK_ALLOCATED();

 public:
  // Reads them from `object`, or gives none if that threw. V8 has checked the
  // descriptor that the page gave, but `object`, which it made for the trap,
  // inherits from Object.prototype what the page has put there since.
  static std::optional<DescriptorFields> From(v8::Local<v8::Context> context,
                                              v8::Local<v8::Object> object) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const auto read = [&](std::string_view name, v8::Local<v8::Value>& value) {
      const v8::Local<v8::String> key = ToV8StringFromUtf8(isolate, name);
      bool has = false;
      return object->Has(context, key).To(&has) &&
             (!has || object->Get(context, key).ToLocal(&value));
    };
    const auto read_flag = [&](std::string_view name,
                               std::optional<bool>& flag) {
      v8::Local<v8::Value> value;
      if (!read(name, value)) {
        return false;
      }
      if (!value.IsEmpty()) {
        flag = value->BooleanValue(isolate);
      }
      return true;
    };
    DescriptorFields fields;
    if (!read_flag("enumerable", fields.enumerable) ||
        !read_flag("configurable", fields.configurable) ||
        !read("value", fields.value) ||
        !read_flag("writable", fields.writable) || !read("get", fields.get)) {
      return std::nullopt;
    }
    if (!IsFunctionOrUndefined(fields.get)) {
      ExceptionState(isolate).ThrowTypeError("Getter must be a function.");
      return std::nullopt;
    }
    if (!read("set", fields.set)) {
      return std::nullopt;
    }
    if (!IsFunctionOrUndefined(fields.set)) {
      ExceptionState(isolate).ThrowTypeError("Setter must be a function.");
      return std::nullopt;
    }
    if (fields.IsAccessor() && (!fields.value.IsEmpty() || fields.writable)) {
      ExceptionState(isolate).ThrowTypeError(
          "Invalid property descriptor. Cannot both specify accessors and a "
          "value or writable attribute");
      return std::nullopt;
    }
    return fields;
  }

  bool IsAccessor() const { return !get.IsEmpty() || !set.IsEmpty(); }

  // Empty for a field that is not there.
  std::optional<bool> enumerable;
  std::optional<bool> configurable;
  std::optional<bool> writable;
  v8::Local<v8::Value> value;
  v8::Local<v8::Value> get;
  v8::Local<v8::Value> set;

 private:
  static bool IsFunctionOrUndefined(v8::Local<v8::Value> accessor) {
    return accessor.IsEmpty() || accessor->IsUndefined() ||
           accessor->IsFunction();
  }
};

}  // namespace

// The traps of the Proxy. Each is called with the Proxy's target, the empty
// Array, which holds the properties that are neither an index nor the length.
// https://webidl.spec.whatwg.org/#creating-an-observable-array-exotic-object
class ObservableArray::Handler {
 public:
  Handler() = delete;

  static v8::Local<v8::Object> Create(v8::Isolate* isolate,
                                      v8::Local<v8::Context> context,
                                      ObservableArray* array) {
    const v8::Local<v8::Object> data = PerIsolateData::From(isolate)
                                           ->HolderTemplate(isolate)
                                           ->NewInstance(context)
                                           .ToLocalChecked();
    v8::Object::Wrap<kObservableArrayTag>(isolate, data, array);
    static constexpr auto kTraps =
        std::to_array<std::pair<const char*, v8::FunctionCallback>>({
            {"defineProperty", &DefineProperty},
            {"deleteProperty", &DeleteProperty},
            {"get", &Get},
            {"getOwnPropertyDescriptor", &GetOwnPropertyDescriptor},
            {"has", &Has},
            {"ownKeys", &OwnKeys},
            {"preventExtensions", &PreventExtensions},
            {"set", &Set},
        });
    // One by one: V8 looks for a trap that it knows by its name, such as `get`,
    // only where a map says that there may be one, which the map of an object
    // that v8::Object::New() makes with its properties does not.
    const v8::Local<v8::Object> handler = v8::Object::New(isolate);
    CHECK(handler->SetPrototype(context, v8::Null(isolate)).FromJust());
    for (const auto& [name, trap] : kTraps) {
      CHECK(handler
                ->CreateDataProperty(
                    context, ToV8StringFromUtf8(isolate, name),
                    v8::Function::New(context, trap, data, /*length=*/0,
                                      v8::ConstructorBehavior::kThrow)
                        .ToLocalChecked())
                .FromJust());
    }
    return handler;
  }

 private:
  // One call of a trap.
  struct Call {
    STACK_ALLOCATED();

   public:
    explicit Call(const v8::FunctionCallbackInfo<v8::Value>& info)
        : isolate(info.GetIsolate()),
          context(isolate->GetCurrentContext()),
          array(*v8::Object::Unwrap<kObservableArrayTag, ObservableArray>(
              isolate,
              info.Data().As<v8::Object>())),
          target(info[0].As<v8::Object>()) {
      if (info.Length() > 1) {
        property = info[1].As<v8::Name>();
        if (property->IsString()) {
          v8::Local<v8::Uint32> number;
          if (property->ToArrayIndex(context).ToLocal(&number)) {
            index = number->Value();
          }
          is_length = !index && property.As<v8::String>()->StringEquals(
                                    ToV8StringFromUtf8(isolate, "length"));
        }
      }
    }

    v8::Isolate* const isolate;
    const v8::Local<v8::Context> context;
    ObservableArray& array;
    const v8::Local<v8::Object> target;
    v8::Local<v8::Name> property;
    // What the property is, if it is one of the list's.
    std::optional<uint32_t> index;
    bool is_length = false;
  };

  // https://webidl.spec.whatwg.org/#es-observable-array-defineProperty
  static void DefineProperty(const v8::FunctionCallbackInfo<v8::Value>& info) {
    Call call(info);
    const std::optional<DescriptorFields> fields =
        DescriptorFields::From(call.context, info[2].As<v8::Object>());
    if (!fields) {
      return;
    }
    const v8::Local<v8::Value> value =
        fields->value.IsEmpty()
            ? v8::Local<v8::Value>(v8::Undefined(call.isolate))
            : fields->value;
    if (call.index) {
      if (fields->IsAccessor() || !fields->configurable.value_or(true) ||
          !fields->enumerable.value_or(true) ||
          !fields->writable.value_or(true)) {
        info.GetReturnValue().Set(false);
        return;
      }
      // As Blink, this says that it is done also where an index past the end
      // changed nothing.
      if (SetIndexedValue(call, value)) {
        info.GetReturnValue().Set(true);
      }
      return;
    }
    if (call.is_length) {
      if (fields->IsAccessor() || fields->configurable.value_or(false) ||
          fields->enumerable.value_or(false) ||
          !fields->writable.value_or(true)) {
        info.GetReturnValue().Set(false);
        return;
      }
      if (SetLengthTo(call, value)) {
        info.GetReturnValue().Set(true);
      }
      return;
    }
    const auto define = [&](v8::PropertyDescriptor& descriptor) {
      if (fields->configurable) {
        descriptor.set_configurable(*fields->configurable);
      }
      if (fields->enumerable) {
        descriptor.set_enumerable(*fields->enumerable);
      }
      bool is_defined = false;
      if (call.target->DefineProperty(call.context, call.property, descriptor)
              .To(&is_defined)) {
        info.GetReturnValue().Set(is_defined);
      }
    };
    if (fields->IsAccessor()) {
      const auto or_undefined = [&](v8::Local<v8::Value> function) {
        return function.IsEmpty()
                   ? v8::Local<v8::Value>(v8::Undefined(call.isolate))
                   : function;
      };
      v8::PropertyDescriptor descriptor(or_undefined(fields->get),
                                        or_undefined(fields->set));
      define(descriptor);
    } else {
      v8::PropertyDescriptor descriptor(value,
                                        fields->writable.value_or(false));
      define(descriptor);
    }
  }

  // https://webidl.spec.whatwg.org/#es-observable-array-deleteProperty
  static void DeleteProperty(const v8::FunctionCallbackInfo<v8::Value>& info) {
    const Call call(info);
    if (call.index) {
      const uint32_t size = call.array.Size();
      const bool is_last = size != 0 && *call.index == size - 1;
      if (is_last) {
        call.array.RemoveLastElement();
      }
      info.GetReturnValue().Set(is_last);
      return;
    }
    if (call.is_length) {
      info.GetReturnValue().Set(false);
      return;
    }
    bool is_deleted = false;
    if (call.target->Delete(call.context, call.property).To(&is_deleted)) {
      info.GetReturnValue().Set(is_deleted);
    }
  }

  // https://webidl.spec.whatwg.org/#es-observable-array-get
  static void Get(const v8::FunctionCallbackInfo<v8::Value>& info) {
    const Call call(info);
    if (call.index) {
      if (*call.index < call.array.Size()) {
        info.GetReturnValue().Set(
            call.array.ElementToV8(call.isolate, *call.index));
      }
      return;
    }
    if (call.is_length) {
      info.GetReturnValue().Set(call.array.Size());
      return;
    }
    v8::Local<v8::Value> value;
    if (call.target->Get(call.context, call.property).ToLocal(&value)) {
      info.GetReturnValue().Set(value);
    }
  }

  // https://webidl.spec.whatwg.org/#es-observable-array-getOwnPropertyDescriptor
  static void GetOwnPropertyDescriptor(
      const v8::FunctionCallbackInfo<v8::Value>& info) {
    const Call call(info);
    const auto describe = [&](v8::Local<v8::Value> value, bool is_element) {
      const v8::Local<v8::Value> flag =
          v8::Boolean::New(call.isolate, is_element);
      const std::pair<std::string_view, v8::Local<v8::Value>> fields[] = {
          {"value", value},
          {"writable", v8::True(call.isolate)},
          {"enumerable", flag},
          {"configurable", flag}};
      // An ordinary object, from which V8 reads also what a page has put on
      // Object.prototype.
      const v8::Local<v8::Object> descriptor = v8::Object::New(call.isolate);
      for (const auto& [name, field] : fields) {
        if (!descriptor
                 ->CreateDataProperty(call.context,
                                      ToV8StringFromUtf8(call.isolate, name),
                                      field)
                 .FromMaybe(false)) {
          return;
        }
      }
      info.GetReturnValue().Set(descriptor);
    };
    if (call.index) {
      if (*call.index < call.array.Size()) {
        describe(call.array.ElementToV8(call.isolate, *call.index),
                 /*is_element=*/true);
      }
      return;
    }
    if (call.is_length) {
      describe(v8::Integer::NewFromUnsigned(call.isolate, call.array.Size()),
               /*is_element=*/false);
      return;
    }
    v8::Local<v8::Value> value;
    if (call.target->GetOwnPropertyDescriptor(call.context, call.property)
            .ToLocal(&value)) {
      info.GetReturnValue().Set(value);
    }
  }

  // https://webidl.spec.whatwg.org/#es-observable-array-has
  static void Has(const v8::FunctionCallbackInfo<v8::Value>& info) {
    const Call call(info);
    if (call.index) {
      info.GetReturnValue().Set(*call.index < call.array.Size());
      return;
    }
    if (call.is_length) {
      info.GetReturnValue().Set(true);
      return;
    }
    bool has = false;
    if (call.target->Has(call.context, call.property).To(&has)) {
      info.GetReturnValue().Set(has);
    }
  }

  // https://webidl.spec.whatwg.org/#es-observable-array-ownKeys
  static void OwnKeys(const v8::FunctionCallbackInfo<v8::Value>& info) {
    const Call call(info);
    std::vector<v8::Local<v8::Value>> keys;
    for (uint32_t i = 0; i < call.array.Size(); ++i) {
      keys.push_back(ToV8StringFromUtf8(call.isolate, base::NumberToString(i)));
    }
    v8::Local<v8::Array> own;
    if (!call.target->GetOwnPropertyNames(call.context, v8::ALL_PROPERTIES)
             .ToLocal(&own)) {
      return;
    }
    for (uint32_t i = 0; i < own->Length(); ++i) {
      v8::Local<v8::Value> name;
      if (!own->Get(call.context, i).ToLocal(&name)) {
        return;
      }
      keys.push_back(name);
    }
    info.GetReturnValue().Set(ToV8Array(call.isolate, keys));
  }

  // https://webidl.spec.whatwg.org/#es-observable-array-preventExtensions
  static void PreventExtensions(
      const v8::FunctionCallbackInfo<v8::Value>& info) {
    info.GetReturnValue().Set(false);
  }

  // https://webidl.spec.whatwg.org/#es-observable-array-set
  static void Set(const v8::FunctionCallbackInfo<v8::Value>& info) {
    Call call(info);
    if (call.index || call.is_length) {
      const std::optional<bool> is_set = call.index
                                             ? SetIndexedValue(call, info[2])
                                             : SetLengthTo(call, info[2]);
      if (is_set) {
        info.GetReturnValue().Set(*is_set);
      }
      return;
    }
    bool is_set = false;
    if (call.target->Set(call.context, call.property, info[2]).To(&is_set)) {
      info.GetReturnValue().Set(is_set);
    }
  }

  // Each says whether the list took the value, or nothing if that threw.

  // https://webidl.spec.whatwg.org/#observable-array-exotic-object-set-the-indexed-value
  static std::optional<bool> SetIndexedValue(Call& call,
                                             v8::Local<v8::Value> value) {
    if (call.array.Size() < *call.index) {
      return false;
    }
    ExceptionState exception_state(call.isolate);
    call.array.SetElement(*call.index, value, exception_state);
    return exception_state.HadException() ? std::nullopt : std::optional(true);
  }

  // https://webidl.spec.whatwg.org/#observable-array-exotic-object-set-the-length
  static std::optional<bool> SetLengthTo(Call& call,
                                         v8::Local<v8::Value> value) {
    v8::Local<v8::Uint32> length;
    v8::Local<v8::Number> number;
    if (!value->ToUint32(call.context).ToLocal(&length) ||
        !value->ToNumber(call.context).ToLocal(&number)) {
      return std::nullopt;
    }
    if (length->Value() != number->Value()) {
      ExceptionState(call.isolate)
          .ThrowRangeError("The provided length is invalid.");
      return std::nullopt;
    }
    return call.array.SetLength(length->Value());
  }
};

ObservableArray::ObservableArray() = default;

ObservableArray::~ObservableArray() = default;

const char* ObservableArray::GetHumanReadableName() const {
  return "ObservableArray";
}

void ObservableArray::Trace(cppgc::Visitor* visitor) const {
  v8::Object::Wrappable::Trace(visitor);
  visitor->Trace(array_);
}

v8::Local<v8::Object> ObservableArray::ToV8(v8::Isolate* isolate) {
  if (array_.IsEmpty()) {
    const v8::Local<v8::Context> context =
        ReceiverRealmScope::CreationContext(isolate);
    const v8::Context::Scope context_scope(context);
    array_.Reset(isolate,
                 v8::Proxy::New(context, v8::Array::New(isolate),
                                Handler::Create(isolate, context, this))
                     .ToLocalChecked());
  }
  return array_.Get(isolate);
}

bool ObservableArray::SetLength(uint32_t length) {
  if (Size() < length) {
    return false;
  }
  while (Size() > length) {
    RemoveLastElement();
  }
  return true;
}

}  // namespace mitto::bindings
