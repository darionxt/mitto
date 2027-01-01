// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/media_key_system_access.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_media_key_system_access.h"
#include "mitto/dom/script_values.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// ConvertCapabilities(), of the one that a configuration has, or of none for a
// stream that the page did not ask for. A page that names no encryption scheme
// reads null, which says that Chrome knows the member.
v8::Local<v8::Array> CapabilitiesOf(
    v8::Isolate* isolate,
    const std::optional<media::KeySystemCapability>& capability) {
  if (!capability) {
    return v8::Array::New(isolate);
  }
  v8::Local<v8::Value> value = PlainObject(
      isolate,
      {{"contentType", bindings::ToV8String(isolate, capability->content_type)},
       {"encryptionScheme",
        bindings::ToV8NullableString(isolate, capability->encryption_scheme)},
       {"robustness", bindings::ToV8String(isolate, capability->robustness)}});
  return v8::Array::New(isolate, &value, 1);
}

}  // namespace

// static
MediaKeySystemAccess* MediaKeySystemAccess::Create(
    std::u16string key_system,
    media::KeySystemConfiguration configuration) {
  return bindings::MakeGarbageCollected<MediaKeySystemAccess>(
      std::move(key_system), std::move(configuration));
}

// static
bindings::ScriptWrappable* MediaKeySystemAccess::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<MediaKeySystemAccess>(
      info, bindings::V8MediaKeySystemAccess::kWrapperTypeInfo);
}

MediaKeySystemAccess::MediaKeySystemAccess() = default;
MediaKeySystemAccess::MediaKeySystemAccess(
    std::u16string key_system,
    media::KeySystemConfiguration configuration)
    : key_system_(std::move(key_system)),
      configuration_(std::move(configuration)) {}
MediaKeySystemAccess::~MediaKeySystemAccess() = default;

const bindings::WrapperTypeInfo* MediaKeySystemAccess::GetWrapperTypeInfo()
    const {
  return &bindings::V8MediaKeySystemAccess::kWrapperTypeInfo;
}

// A new object each time, which has every member, of the receiver's realm, as
// Blink converts a dictionary with the receiver's ScriptState.
v8::Local<v8::Object> MediaKeySystemAccess::GetConfiguration() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope context_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  std::vector<std::u16string> init_data_types;
  if (!configuration_.init_data_type.empty()) {
    init_data_types.push_back(configuration_.init_data_type);
  }
  return PlainObject(
      isolate,
      {{"audioCapabilities", CapabilitiesOf(isolate, configuration_.audio)},
       {"distinctiveIdentifier",
        bindings::ToV8String(isolate, configuration_.distinctive_identifier)},
       {"initDataTypes", bindings::ToV8StringArray(isolate, init_data_types)},
       {"label", v8::String::Empty(isolate)},
       {"persistentState",
        bindings::ToV8String(isolate, configuration_.persistent_state)},
       {"sessionTypes",
        bindings::ToV8StringArray(isolate, configuration_.session_types)},
       {"videoCapabilities", CapabilitiesOf(isolate, configuration_.video)}});
}

}  // namespace mitto
