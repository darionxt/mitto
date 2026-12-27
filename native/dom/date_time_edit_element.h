// The part of a date or time input that shows its value, as wide as its fields
// need for the widest text that each can show, as Blink's DateTimeEditElement
// and its fields have it. In Blink each field is a node that keys edit. Here
// they are one text (docs/runtime.md, "Layout").
//
// Upstream: third_party/blink/renderer/core/html/forms/date_time_edit_element.h
// Upstream:
// third_party/blink/renderer/core/html/forms/date_time_edit_element.cc
// Upstream:
// third_party/blink/renderer/core/html/forms/date_time_field_element.cc
// Upstream:
// third_party/blink/renderer/core/html/forms/date_time_field_elements.cc
// Upstream:
// third_party/blink/renderer/core/html/forms/date_time_numeric_field_element.cc
// Upstream:
// third_party/blink/renderer/core/html/forms/date_time_symbolic_field_element.cc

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
    // What it has room for, first what it shows.
    std::vector<std::u16string> texts;
  };

  static DateTimeEditElement* Create(Document& document);

  explicit DateTimeEditElement(Document& document);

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
