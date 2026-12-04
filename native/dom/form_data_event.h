// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's FormDataEvent, which a form fires at itself, bubbling
// and not cancelable, once it has constructed its entry list, with the
// FormData that holds the list, so that a listener can add entries to it
// (html_form_element.h).
//
// Upstream: third_party/blink/renderer/core/html/forms/form_data_event.h
// Upstream: third_party/blink/renderer/core/html/forms/form_data_event.cc

#ifndef MITTO_DOM_FORM_DATA_EVENT_H_
#define MITTO_DOM_FORM_DATA_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class FormData;

class FormDataEvent final : public Event {
 public:
  // The formdata event of a form's entry list.
  static FormDataEvent* Create(mitto::FormData& form_data);
  // The constructor of the interface, whose dictionary must hold formData.
  static FormDataEvent* Create(const std::u16string& type,
                               const bindings::FormDataEventInit& init);

  explicit FormDataEvent(mitto::FormData& form_data);
  FormDataEvent(const std::u16string& type,
                const bindings::FormDataEventInit& init);
  ~FormDataEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface: the type is named in full, as the method
  // takes its name.
  mitto::FormData* FormData() const { return form_data_.Get(); }

 private:
  const cppgc::Member<mitto::FormData> form_data_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FORM_DATA_EVENT_H_
