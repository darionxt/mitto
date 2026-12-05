// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/form_data_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_form_data_event.h"
#include "mitto/dom/form_data.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

bindings::EventInit FormDataEventInit() {
  bindings::EventInit init;
  init.bubbles = true;
  return init;
}

}  // namespace

// static
FormDataEvent* FormDataEvent::Create(mitto::FormData& form_data) {
  return bindings::MakeGarbageCollected<FormDataEvent>(form_data);
}

// static
FormDataEvent* FormDataEvent::Create(const std::u16string& type,
                                     const bindings::FormDataEventInit& init) {
  return bindings::MakeGarbageCollected<FormDataEvent>(type, init);
}

FormDataEvent::FormDataEvent(mitto::FormData& form_data)
    : Event(u"formdata", FormDataEventInit()), form_data_(&form_data) {}

FormDataEvent::FormDataEvent(const std::u16string& type,
                             const bindings::FormDataEventInit& init)
    // The bindings convert only a dictionary that holds the required
    // formData.
    : Event(type, init), form_data_(*init.form_data) {}

FormDataEvent::~FormDataEvent() = default;

const bindings::WrapperTypeInfo* FormDataEvent::GetWrapperTypeInfo() const {
  return &bindings::V8FormDataEvent::kWrapperTypeInfo;
}

void FormDataEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(form_data_);
}

}  // namespace mitto
