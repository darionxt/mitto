// Copyright 2020 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a caller of another origin reaches of a window or a Location: the
// members that Web IDL's [CrossOrigin] lets it reach, the HTML Standard's
// CrossOriginPropertyFallback, and a window's children by index and by name,
// as the WindowProxy and Location exotic objects give them, with a
// SecurityError for any other property.
//
// V8 asks for them through the interceptors that a template's access check
// has beside its callback: once the callback has refused the caller, V8 calls
// them in place of the object's own properties, and calls the isolate's
// failed access check callback for what they do not cover, such as
// [[Delete]] and [[SetPrototypeOf]]. The bindings of an interface with
// [CrossOrigin] members give its tables, which bind_gen generates as
// kCrossOriginAttributeTable and kCrossOriginOperationTable, and these
// callbacks read them, as bind_gen's generated ones do.
//
// Upstream: third_party/blink/renderer/platform/bindings/v8_cross_origin_property_support.h
// Upstream: third_party/blink/renderer/platform/bindings/v8_cross_origin_property_support.cc
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/interface.py

#ifndef MITTO_BINDINGS_CROSS_ORIGIN_PROPERTIES_H_
#define MITTO_BINDINGS_CROSS_ORIGIN_PROPERTIES_H_

#include <stdint.h>

#include <string>

#include "base/containers/span.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-template.h"

namespace mitto::bindings {

struct MemberInfo;

// An attribute with [CrossOrigin].
struct CrossOriginAttributeTableEntry {
  // RAW_PTR_EXCLUSION: #global-scope, as in WrapperTypeInfo.
  RAW_PTR_EXCLUSION const char* name;
  // The callbacks of the getter's and the setter's functions, which a
  // property descriptor gives, or null for none: those of the attribute's own
  // functions.
  v8::FunctionCallback get_callback;
  v8::FunctionCallback set_callback;
  // What a read and a write of the property call, or null where a caller of
  // another origin may not: bind_gen's callbacks named "...CrossOrigin".
  v8::NamedPropertyGetterCallback get_value;
  v8::NamedPropertySetterCallbackV2 set_value;
};

// An operation with [CrossOrigin].
struct CrossOriginOperationTableEntry {
  // RAW_PTR_EXCLUSION: #global-scope, as in WrapperTypeInfo.
  RAW_PTR_EXCLUSION const char* name;
  v8::FunctionCallback callback;
  int length;
  // The member of a Known Gap's callback, which is its function's data, or
  // null.
  RAW_PTR_EXCLUSION const MemberInfo* known_gap;
};

struct CrossOriginProperties {
  // RAW_PTR_EXCLUSION: #global-scope, as in WrapperTypeInfo: these point to
  // the bindings' constant tables.
  RAW_PTR_EXCLUSION const WrapperTypeInfo* wrapper_type_info;
  RAW_PTR_EXCLUSION base::span<const CrossOriginAttributeTableEntry> attributes;
  RAW_PTR_EXCLUSION base::span<const CrossOriginOperationTableEntry> operations;
  // BindingSecurity::FailedAccessCheckFor(): throws the SecurityError of the
  // current context's caller for `holder`, of the window that it is or whose
  // Location it is.
  void (*failed_access_check)(v8::Isolate* isolate,
                              v8::Local<v8::Object> holder);
  // A window's: the number of its frame's children, the window of the child of
  // an index below it, and that of the child of a name that the caller may
  // reach, or an empty handle. Null for an interface with no children.
  uint32_t (*length)(v8::Isolate* isolate, v8::Local<v8::Object> holder);
  v8::Local<v8::Value> (*indexed_getter)(v8::Isolate* isolate,
                                         v8::Local<v8::Object> holder,
                                         uint32_t index);
  v8::Local<v8::Value> (*named_getter)(v8::Isolate* isolate,
                                       v8::Local<v8::Object> holder,
                                       const std::u16string& name);
};

// Sets `callback` as the access check of `instance_template`, with the
// interceptors above for a caller that it refuses, as bind_gen's
// make_cross_origin_property_callbacks_and_install_node() does, and
// `properties` as the access check's data, as Blink's is the interface's
// WrapperTypeInfo.
void InstallCrossOriginProperties(
    v8::Isolate* isolate,
    v8::Local<v8::ObjectTemplate> instance_template,
    v8::AccessCheckCallback callback,
    const CrossOriginProperties& properties);

// V8Initializer::FailedAccessCheckCallbackInMainThread(), for what V8 refuses
// itself, such as [[SetPrototypeOf]]: the SecurityError of the interface whose
// access check `data` is, InstallCrossOriginProperties()'s, for `holder`.
void ReportFailedAccessCheck(v8::Isolate* isolate,
                             v8::Local<v8::Object> holder,
                             v8::Local<v8::Value> data);

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_CROSS_ORIGIN_PROPERTIES_H_
