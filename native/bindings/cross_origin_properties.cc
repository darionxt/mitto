// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/bindings/cross_origin_properties.h"

#include <string>
#include <string_view>
#include <tuple>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/interface_table.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto::bindings {

namespace {

template <typename T>
const CrossOriginProperties& PropertiesOf(
    const v8::PropertyCallbackInfo<T>& info) {
  return *static_cast<const CrossOriginProperties*>(
      info.Data().template As<v8::External>()->Value(
          kCrossOriginPropertiesTag));
}

std::string Utf8Of(v8::Isolate* isolate, v8::Local<v8::Name> name) {
  const v8::String::Utf8Value utf8(isolate, name);
  // SAFETY: Utf8Value holds length() bytes at *utf8.
  return std::string(UNSAFE_BUFFERS(std::string_view(*utf8, utf8.length())));
}

std::u16string StringOf(v8::Isolate* isolate, v8::Local<v8::Name> name) {
  // Called for strings alone, which convert without throwing.
  std::u16string result;
  std::ignore = FromV8String(isolate, name, &result);
  return result;
}

// GetCrossOriginFunction(): the function of `callback` in the current
// context, of a template with the interface's signature that the isolate keeps
// for `key`, so that a context gets the same function each time.
v8::MaybeLocal<v8::Function> CrossOriginFunction(
    v8::Isolate* isolate,
    const void* key,
    std::string_view name,
    v8::FunctionCallback callback,
    int length,
    const MemberInfo* known_gap,
    const WrapperTypeInfo& info,
    v8::ExceptionContext exception_context) {
  PerIsolateData* const data = PerIsolateData::From(isolate);
  v8::Local<v8::FunctionTemplate> function_template =
      data->FindCrossOriginFunctionTemplate(isolate, key);
  if (function_template.IsEmpty()) {
    function_template = v8::FunctionTemplate::New(
        isolate, callback,
        known_gap ? DataOfMember(isolate, *known_gap) : v8::Local<v8::Value>(),
        v8::Signature::New(isolate, data->InterfaceTemplate(isolate, &info)),
        length, v8::ConstructorBehavior::kThrow,
        v8::SideEffectType::kHasSideEffect);
    function_template->SetClassName(ToV8StringFromUtf8(isolate, name));
    function_template->SetInterfaceName(
        ToV8StringFromUtf8(isolate, info.interface_name));
    function_template->SetExceptionContext(exception_context);
    data->AddCrossOriginFunctionTemplate(isolate, key, function_template);
  }
  return function_template->GetFunction(isolate->GetCurrentContext());
}

v8::MaybeLocal<v8::Function> OperationFunction(
    v8::Isolate* isolate,
    const CrossOriginProperties& properties,
    const CrossOriginOperationTableEntry& operation) {
  return CrossOriginFunction(isolate, &operation, operation.name,
                             operation.callback, operation.length,
                             operation.known_gap, *properties.wrapper_type_info,
                             v8::ExceptionContext::kOperation);
}

// GetCrossOriginGetterSetter(): the getter's function, of length 0, or the
// setter's, of length 1, or undefined for none.
v8::MaybeLocal<v8::Value> AccessorFunction(
    v8::Isolate* isolate,
    const CrossOriginProperties& properties,
    const v8::FunctionCallback& callback,
    std::string_view attribute_name,
    bool setter) {
  if (!callback) {
    return v8::Undefined(isolate);
  }
  v8::Local<v8::Function> function;
  if (!CrossOriginFunction(
           isolate, &callback,
           base::StrCat({setter ? "set " : "get ", attribute_name}), callback,
           setter ? 1 : 0, /*known_gap=*/nullptr, *properties.wrapper_type_info,
           setter ? v8::ExceptionContext::kAttributeSet
                  : v8::ExceptionContext::kAttributeGet)
           .ToLocal(&function)) {
    return v8::MaybeLocal<v8::Value>();
  }
  return function;
}

// The HTML Standard's CrossOriginPropertyFallback(P): the names that a window
// of another origin gives as undefined.
bool IsSupportedInCrossOriginPropertyFallback(v8::Isolate* isolate,
                                              v8::Local<v8::Name> name) {
  return (name->IsString() && name->StrictEquals(v8::String::NewFromUtf8Literal(
                                  isolate, "then"))) ||
         name == v8::Symbol::GetToStringTag(isolate) ||
         name == v8::Symbol::GetHasInstance(isolate) ||
         name == v8::Symbol::GetIsConcatSpreadable(isolate);
}

// Blink's V8SetReturnValue() of a v8::PropertyDescriptor, which makes the
// object of FromPropertyDescriptor(): a data property that is not writable,
// or an accessor property, both configurable.
template <typename T>
void SetDataDescriptor(const v8::PropertyCallbackInfo<T>& info,
                       v8::Local<v8::Value> value,
                       bool enumerable) {
  v8::Isolate* const isolate = info.GetIsolate();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Object> descriptor = v8::Object::New(isolate);
  const auto add = [&](const char* name, v8::Local<v8::Value> field) {
    return descriptor->CreateDataProperty(
        context, ToV8StringFromUtf8(isolate, name), field);
  };
  bool added;
  if (add("value", value).To(&added) &&
      add("writable", v8::False(isolate)).To(&added) &&
      add("enumerable", v8::Boolean::New(isolate, enumerable)).To(&added) &&
      add("configurable", v8::True(isolate)).To(&added)) {
    info.GetReturnValue().Set(descriptor);
  }
}

void SetAccessorDescriptor(const v8::PropertyCallbackInfo<v8::Value>& info,
                           v8::Local<v8::Value> get,
                           v8::Local<v8::Value> set) {
  v8::Isolate* const isolate = info.GetIsolate();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Object> descriptor = v8::Object::New(isolate);
  const auto add = [&](const char* name, v8::Local<v8::Value> field) {
    return descriptor->CreateDataProperty(
        context, ToV8StringFromUtf8(isolate, name), field);
  };
  bool added;
  if (add("get", get).To(&added) && add("set", set).To(&added) &&
      add("enumerable", v8::False(isolate)).To(&added) &&
      add("configurable", v8::True(isolate)).To(&added)) {
    info.GetReturnValue().Set(descriptor);
  }
}

template <typename T>
v8::Intercepted Refuse(const v8::PropertyCallbackInfo<T>& info) {
  PropertiesOf(info).failed_access_check(info.GetIsolate(), info.Holder());
  return v8::Intercepted::kYes;
}

// The named interceptors.

v8::Intercepted NamedGetter(v8::Local<v8::Name> name,
                            const v8::PropertyCallbackInfo<v8::Value>& info) {
  v8::Isolate* const isolate = info.GetIsolate();
  const CrossOriginProperties& properties = PropertiesOf(info);
  if (name->IsString()) {
    const std::string key = Utf8Of(isolate, name);
    for (const CrossOriginAttributeTableEntry& attribute :
         properties.attributes) {
      if (key != attribute.name) {
        continue;
      }
      if (!attribute.get_value) {
        return Refuse(info);
      }
      return attribute.get_value(name, info);
    }
    for (const CrossOriginOperationTableEntry& operation :
         properties.operations) {
      if (key != operation.name) {
        continue;
      }
      v8::Local<v8::Function> function;
      if (OperationFunction(isolate, properties, operation)
              .ToLocal(&function)) {
        info.GetReturnValue().Set(function);
      }
      return v8::Intercepted::kYes;
    }
    // A window's document-tree child navigable target name property set.
    if (properties.named_getter) {
      const v8::Local<v8::Value> child = properties.named_getter(
          isolate, info.Holder(), StringOf(isolate, name));
      if (!child.IsEmpty()) {
        info.GetReturnValue().Set(child);
        return v8::Intercepted::kYes;
      }
    }
  }
  if (IsSupportedInCrossOriginPropertyFallback(isolate, name)) {
    info.GetReturnValue().SetUndefined();
    return v8::Intercepted::kYes;
  }
  return Refuse(info);
}

v8::Intercepted NamedSetter(v8::Local<v8::Name> name,
                            v8::Local<v8::Value> value,
                            const v8::PropertyCallbackInfo<v8::Boolean>& info) {
  const CrossOriginProperties& properties = PropertiesOf(info);
  if (name->IsString()) {
    const std::string key = Utf8Of(info.GetIsolate(), name);
    for (const CrossOriginAttributeTableEntry& attribute :
         properties.attributes) {
      if (key == attribute.name && attribute.set_value) {
        return attribute.set_value(name, value, info);
      }
    }
  }
  return Refuse(info);
}

v8::Intercepted NamedDeleter(
    v8::Local<v8::Name> name,
    const v8::PropertyCallbackInfo<v8::Boolean>& info) {
  return Refuse(info);
}

v8::Intercepted NamedDefiner(
    v8::Local<v8::Name> name,
    const v8::PropertyDescriptor& descriptor,
    const v8::PropertyCallbackInfo<v8::Boolean>& info) {
  return Refuse(info);
}

// CrossOriginGetOwnPropertyHelper(O, P), then CrossOriginPropertyFallback(P).
v8::Intercepted NamedDescriptor(
    v8::Local<v8::Name> name,
    const v8::PropertyCallbackInfo<v8::Value>& info) {
  v8::Isolate* const isolate = info.GetIsolate();
  const CrossOriginProperties& properties = PropertiesOf(info);
  if (name->IsString()) {
    const std::string key = Utf8Of(isolate, name);
    for (const CrossOriginAttributeTableEntry& attribute :
         properties.attributes) {
      if (key != attribute.name) {
        continue;
      }
      v8::Local<v8::Value> get;
      v8::Local<v8::Value> set;
      if (AccessorFunction(isolate, properties, attribute.get_callback,
                           attribute.name, /*setter=*/false)
              .ToLocal(&get) &&
          AccessorFunction(isolate, properties, attribute.set_callback,
                           attribute.name, /*setter=*/true)
              .ToLocal(&set)) {
        SetAccessorDescriptor(info, get, set);
      }
      return v8::Intercepted::kYes;
    }
    for (const CrossOriginOperationTableEntry& operation :
         properties.operations) {
      if (key != operation.name) {
        continue;
      }
      v8::Local<v8::Function> function;
      if (OperationFunction(isolate, properties, operation)
              .ToLocal(&function)) {
        SetDataDescriptor(info, function, /*enumerable=*/false);
      }
      return v8::Intercepted::kYes;
    }
    if (properties.named_getter) {
      const v8::Local<v8::Value> child = properties.named_getter(
          isolate, info.Holder(), StringOf(isolate, name));
      if (!child.IsEmpty()) {
        SetDataDescriptor(info, child, /*enumerable=*/false);
        return v8::Intercepted::kYes;
      }
    }
  }
  if (IsSupportedInCrossOriginPropertyFallback(isolate, name)) {
    SetDataDescriptor(info, v8::Undefined(isolate), /*enumerable=*/false);
    return v8::Intercepted::kYes;
  }
  return Refuse(info);
}

// As bind_gen's, a string that names no member is not intercepted, and V8
// calls the failed access check callback for it.
v8::Intercepted NamedQuery(v8::Local<v8::Name> name,
                           const v8::PropertyCallbackInfo<v8::Integer>& info) {
  v8::Isolate* const isolate = info.GetIsolate();
  const CrossOriginProperties& properties = PropertiesOf(info);
  if (name->IsString()) {
    const std::string key = Utf8Of(isolate, name);
    for (const CrossOriginAttributeTableEntry& attribute :
         properties.attributes) {
      if (key == attribute.name) {
        int32_t attributes = v8::DontEnum;
        if (!attribute.set_callback) {
          attributes |= v8::ReadOnly;
        }
        info.GetReturnValue().Set(attributes);
        return v8::Intercepted::kYes;
      }
    }
    for (const CrossOriginOperationTableEntry& operation :
         properties.operations) {
      if (key == operation.name) {
        info.GetReturnValue().Set(int32_t{v8::DontEnum | v8::ReadOnly});
        return v8::Intercepted::kYes;
      }
    }
    return v8::Intercepted::kNo;
  }
  if (IsSupportedInCrossOriginPropertyFallback(isolate, name)) {
    info.GetReturnValue().Set(int32_t{v8::DontEnum | v8::ReadOnly});
    return v8::Intercepted::kYes;
  }
  return v8::Intercepted::kNo;
}

// CrossOriginOwnPropertyKeys(O): the members' names, then the fallback's.
void NamedEnumerator(const v8::PropertyCallbackInfo<v8::Array>& info) {
  v8::Isolate* const isolate = info.GetIsolate();
  const CrossOriginProperties& properties = PropertiesOf(info);
  v8::LocalVector<v8::Value> names(isolate);
  for (const CrossOriginAttributeTableEntry& attribute :
       properties.attributes) {
    names.push_back(ToV8StringFromUtf8(isolate, attribute.name));
  }
  for (const CrossOriginOperationTableEntry& operation :
       properties.operations) {
    names.push_back(ToV8StringFromUtf8(isolate, operation.name));
  }
  names.push_back(v8::String::NewFromUtf8Literal(isolate, "then"));
  names.push_back(v8::Symbol::GetToStringTag(isolate));
  names.push_back(v8::Symbol::GetHasInstance(isolate));
  names.push_back(v8::Symbol::GetIsConcatSpreadable(isolate));
  info.GetReturnValue().Set(
      v8::Array::New(isolate, names.data(), names.size()));
}

// The indexed interceptors: a window's children below its length, and a
// SecurityError for any other index.

v8::Intercepted IndexedGetter(uint32_t index,
                              const v8::PropertyCallbackInfo<v8::Value>& info) {
  v8::Isolate* const isolate = info.GetIsolate();
  const CrossOriginProperties& properties = PropertiesOf(info);
  if (!properties.indexed_getter ||
      index >= properties.length(isolate, info.Holder())) {
    return Refuse(info);
  }
  info.GetReturnValue().Set(
      properties.indexed_getter(isolate, info.Holder(), index));
  return v8::Intercepted::kYes;
}

v8::Intercepted IndexedSetter(
    uint32_t index,
    v8::Local<v8::Value> value,
    const v8::PropertyCallbackInfo<v8::Boolean>& info) {
  return Refuse(info);
}

v8::Intercepted IndexedDeleter(
    uint32_t index,
    const v8::PropertyCallbackInfo<v8::Boolean>& info) {
  return Refuse(info);
}

v8::Intercepted IndexedDefiner(
    uint32_t index,
    const v8::PropertyDescriptor& descriptor,
    const v8::PropertyCallbackInfo<v8::Boolean>& info) {
  return Refuse(info);
}

v8::Intercepted IndexedDescriptor(
    uint32_t index,
    const v8::PropertyCallbackInfo<v8::Value>& info) {
  v8::Isolate* const isolate = info.GetIsolate();
  const CrossOriginProperties& properties = PropertiesOf(info);
  if (!properties.indexed_getter ||
      index >= properties.length(isolate, info.Holder())) {
    return Refuse(info);
  }
  SetDataDescriptor(info,
                    properties.indexed_getter(isolate, info.Holder(), index),
                    /*enumerable=*/true);
  return v8::Intercepted::kYes;
}

void IndexedEnumerator(const v8::PropertyCallbackInfo<v8::Array>& info) {
  v8::Isolate* const isolate = info.GetIsolate();
  const CrossOriginProperties& properties = PropertiesOf(info);
  if (!properties.length) {
    return;
  }
  const uint32_t length = properties.length(isolate, info.Holder());
  v8::LocalVector<v8::Value> indices(isolate);
  indices.reserve(length);
  for (uint32_t index = 0; index < length; ++index) {
    indices.push_back(v8::Integer::NewFromUnsigned(isolate, index));
  }
  info.GetReturnValue().Set(
      v8::Array::New(isolate, indices.data(), indices.size()));
}

}  // namespace

void InstallCrossOriginProperties(
    v8::Isolate* isolate,
    v8::Local<v8::ObjectTemplate> instance_template,
    v8::AccessCheckCallback callback,
    const CrossOriginProperties& properties) {
  const v8::Local<v8::External> data = v8::External::New(
      isolate, const_cast<CrossOriginProperties*>(&properties),
      kCrossOriginPropertiesTag);
  instance_template->SetAccessCheckCallbackAndHandler(
      callback,
      v8::NamedPropertyHandlerConfiguration(
          &NamedGetter, &NamedSetter, &NamedQuery, &NamedDeleter,
          &NamedEnumerator, &NamedDefiner, &NamedDescriptor, data,
          v8::PropertyHandlerFlags::kNone),
      v8::IndexedPropertyHandlerConfiguration(
          &IndexedGetter, &IndexedSetter, /*query=*/nullptr, &IndexedDeleter,
          &IndexedEnumerator, &IndexedDefiner, &IndexedDescriptor, data,
          v8::PropertyHandlerFlags::kNone),
      data);
}

void ReportFailedAccessCheck(v8::Isolate* isolate,
                             v8::Local<v8::Object> holder,
                             v8::Local<v8::Value> data) {
  // Throwing nothing could let a caller through, so an access check of no
  // interface's crashes, as Blink's FindWindow() does.
  CHECK(data->IsExternal());
  static_cast<const CrossOriginProperties*>(
      data.As<v8::External>()->Value(kCrossOriginPropertiesTag))
      ->failed_access_check(isolate, holder);
}

}  // namespace mitto::bindings
