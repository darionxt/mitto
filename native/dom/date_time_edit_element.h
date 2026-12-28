// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// The part of a date or time input that shows its value, as wide as its fields
// need for the widest text that each can show, as Blink's DateTimeEditElement
// and its fields have it. In Blink each field is a node that keys edit. Here
// they are one text (docs/runtime.md, "Layout").
//
// Upstream: third_party/blink/renderer/core/html/forms/date_time_edit_element.h
// Upstream: third_party/blink/renderer/core/html/forms/date_time_edit_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_field_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_field_elements.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_numeric_field_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_symbolic_field_element.cc

#ifndef MITTO_DOM_DATE_TIME_EDIT_ELEMENT_H_
#define MITTO_DOM_DATE_TIME_EDIT_ELEMENT_H_

#include <string>
#include <vector>

#include "mitto/dom/date_components.h"
#include "mitto/dom/html_div_element.h"

namespace mitto {

class ComputedStyleBuilder;
class Document;

class DateTimeEditElement final : public HTMLDivElement {
 public:
  struct LayoutParameters {
    LayoutParameters();
    LayoutParameters(const LayoutParameters&) = delete;
    LayoutParameters& operator=(const LayoutParameters&) = delete;
    ~LayoutParameters();

    // In LDML.
    std::u16string date_time_format;
    // Those of the attributes, or invalid ones.
    DateComponents minimum;
    DateComponents maximum;
    std::u16string placeholder_for_year = u"----";
    bool need_millisecond_field = false;
  };

  // A field, or the text between two of them.
  struct Part {
    Part();
    Part(Part&&);
    Part& operator=(Part&&);
    ~Part();

    bool operator==(const Part&) const = default;

    bool is_field = false;
    // What it shows.
    std::u16string text;
    // What it has room for, in the order in which Blink measures it, which is
    // that of the requests for the page's fonts.
    std::vector<std::u16string> measured;
  };

  static DateTimeEditElement* Create(Document& document);

  explicit DateTimeEditElement(Document& document);
  ~DateTimeEditElement() override;

  // SetValueAsDate(), or SetEmptyValue() for no value, when `date` only says
  // of which type the value is.
  void SetValue(const LayoutParameters& parameters,
                const DateComponents& date,
                bool has_value);

  // Element: Blink's CustomStyleForLayoutObject().
  void AdjustStyle(ComputedStyleBuilder& builder) const override;

 private:
  std::vector<Part> parts_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DATE_TIME_EDIT_ELEMENT_H_
