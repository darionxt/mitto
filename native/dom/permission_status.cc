// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/permission_status.h"

#include "mitto/bindings/v8_permission_status.h"
#include "mitto/dom/event.h"
#include "mitto/dom/permission_status_listener.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

// static
PermissionStatus* PermissionStatus::Create(PermissionStatusListener& listener) {
  return bindings::MakeGarbageCollected<PermissionStatus>(listener);
}

PermissionStatus::PermissionStatus(PermissionStatusListener& listener)
    : listener_(&listener) {}

PermissionStatus::~PermissionStatus() = default;

const bindings::WrapperTypeInfo* PermissionStatus::GetWrapperTypeInfo() const {
  return &bindings::V8PermissionStatus::kWrapperTypeInfo;
}

void PermissionStatus::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(listener_);
  EventTarget::Trace(visitor);
}

void PermissionStatus::OnPermissionStatusChange() {
  const bindings::EventInit init;
  Event* const event = Event::Create(u"change", init);
  event->SetTrusted(true);
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  // The event gets its wrapper before a listener of another realm runs, which
  // would make it in its own.
  event->ToV8(isolate);
  DispatchEvent(event);
}

std::u16string PermissionStatus::Name() const {
  return listener_->name();
}

std::u16string PermissionStatus::State() const {
  return listener_->state();
}

}  // namespace mitto
