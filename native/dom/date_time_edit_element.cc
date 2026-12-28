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
// Upstream: third_party/blink/renderer/core/html/forms/date_time_edit_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_field_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_field_elements.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_numeric_field_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/date_time_symbolic_field_element.cc

#include "mitto/dom/date_time_edit_element.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/memory/raw_ref.h"
#include "base/notreached.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/date_time_format.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/text.h"
#include "mitto/dom/window.h"
#include "mitto/layout/text_utils.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/style_font.h"

namespace mitto {

namespace {

// DateTimeNumericFieldElement::Range.
struct Range {
  int ClampValue(int value) const {
    return std::clamp(value, minimum, maximum);
  }
  bool IsSingleton() const { return minimum == maximum; }

  int minimum;
  int maximum;
};

// The largest hour that a field of the hours from 1 to 12 takes.
int MaximumHour12(const Range& hour23_range) {
  Range range{1, 12};
  if (hour23_range.maximum < 12) {
    range = hour23_range;
  } else if (hour23_range.minimum >= 12) {
    range = {hour23_range.minimum - 12, hour23_range.maximum - 12};
  }
  if (!range.minimum) {
    range.minimum = 12;
  }
  if (!range.maximum) {
    range.maximum = 12;
  }
  return range.minimum > range.maximum ? 12 : range.maximum;
}

// Makes the parts that a format of the locale names.
class DateTimeEditBuilder final : public date_time_format::TokenHandler {
 public:
  // The first two must outlive it.
  DateTimeEditBuilder(const DateTimeEditElement::LayoutParameters& parameters,
                      const DateComponents& date,
                      bool has_value)
      : parameters_(parameters), date_(date), has_value_(has_value) {
    const DateComponents& minimum = parameters.minimum;
    const DateComponents& maximum = parameters.maximum;
    const bool has_range = minimum.GetType() != DateComponents::kInvalid &&
                           maximum.GetType() != DateComponents::kInvalid;
    if ((date.GetType() == DateComponents::kDate ||
         date.GetType() == DateComponents::kDateTimeLocal) &&
        has_range && minimum.FullYear() == maximum.FullYear() &&
        minimum.Month() == maximum.Month() &&
        minimum.MonthDay() <= maximum.MonthDay()) {
      day_range_ = {minimum.MonthDay(), maximum.MonthDay()};
    }
    if ((date.GetType() == DateComponents::kTime || day_range_.IsSingleton()) &&
        has_range && minimum.Hour() <= maximum.Hour()) {
      hour23_range_ = {minimum.Hour(), maximum.Hour()};
    }
    if (hour23_range_.IsSingleton() && minimum.Minute() <= maximum.Minute()) {
      minute_range_ = {minimum.Minute(), maximum.Minute()};
    }
    if (minute_range_.IsSingleton() && minimum.Second() <= maximum.Second()) {
      second_range_ = {minimum.Second(), maximum.Second()};
    }
    if (second_range_.IsSingleton() &&
        minimum.Millisecond() <= maximum.Millisecond()) {
      millisecond_range_ = {minimum.Millisecond(), maximum.Millisecond()};
    }
  }

  // date_time_format::TokenHandler: the formats of the locale, Windows' en-US,
  // have no other fields.
  void VisitField(date_time_format::FieldType type, int count) override {
    Locale& locale = Locale::DefaultLocale();
    const DateComponents& minimum = parameters_->minimum;
    const DateComponents& maximum = parameters_->maximum;
    const bool has_minimum = minimum.GetType() != DateComponents::kInvalid;
    const bool has_maximum = maximum.GetType() != DateComponents::kInvalid;
    const bool is_in_one_year =
        has_minimum && has_maximum && minimum.FullYear() == maximum.FullYear();
    switch (type) {
      case date_time_format::kFieldTypeDayOfMonth:
        AddNumericField(
            locale.QueryString(Locale::StringId::kPlaceholderForDayOfMonth),
            day_range_.maximum, {1, 31}, date_->MonthDay());
        return;
      case date_time_format::kFieldTypeHour12: {
        const int hour = date_->Hour() % 12;
        AddNumericField(u"--", MaximumHour12(hour23_range_), {1, 12},
                        hour ? hour : 12);
        return;
      }
      case date_time_format::kFieldTypeMinute:
        AddNumericField(u"--", minute_range_.maximum, {0, 59}, date_->Minute());
        return;
      case date_time_format::kFieldTypeSecond:
        AddNumericField(u"--", second_range_.maximum, {0, 59}, date_->Second());
        if (parameters_->need_millisecond_field) {
          VisitLiteral(locale.LocalizedDecimalSeparator());
          AddNumericField(u"---", millisecond_range_.maximum, {0, 999},
                          date_->Millisecond());
        }
        return;
      case date_time_format::kFieldTypePeriod:
        AddSymbolicField(locale.TimeAmPmLabels(), date_->Hour() >= 12 ? 1 : 0);
        return;
      case date_time_format::kFieldTypeMonth:
        if (count > 2) {
          AddSymbolicField(
              count == 4 ? locale.MonthLabels() : locale.ShortMonthLabels(),
              date_->Month());
          return;
        }
        AddNumericField(
            locale.QueryString(Locale::StringId::kPlaceholderForMonth),
            is_in_one_year && minimum.Month() <= maximum.Month()
                ? maximum.Month() + 1
                : 12,
            {1, 12}, date_->Month() + 1);
        return;
      case date_time_format::kFieldTypeWeekOfYear:
        AddNumericField(u"--",
                        is_in_one_year && minimum.Week() <= maximum.Week()
                            ? maximum.Week()
                            : DateComponents::kMaximumWeekNumber,
                        {DateComponents::kMinimumWeekNumber,
                         DateComponents::kMaximumWeekNumber},
                        date_->Week());
        return;
      case date_time_format::kFieldTypeYear: {
        const Range limits{DateComponents::MinimumYear(),
                           DateComponents::MaximumYear()};
        // They change places if the maximum comes first.
        AddNumericField(
            parameters_->placeholder_for_year,
            std::max(has_minimum ? minimum.FullYear() : limits.minimum,
                     has_maximum ? maximum.FullYear() : limits.maximum),
            limits, date_->FullYear());
        return;
      }
      default:
        NOTREACHED();
    }
  }

  void VisitLiteral(const std::u16string& text) override {
    DCHECK(!text.empty());
    DateTimeEditElement::Part part;
    part.text = text;
    part.measured = {text};
    parts_.push_back(std::move(part));
  }

  std::vector<DateTimeEditElement::Part> TakeParts() {
    return std::move(parts_);
  }

 private:
  // DateTimeNumericFieldElement::FormatValue().
  static std::u16string FormatValue(int value, const Range& hard_limits) {
    const int digits = hard_limits.maximum > 999  ? 4
                       : hard_limits.maximum > 99 ? 3
                                                  : 2;
    return Locale::DefaultLocale().ConvertToLocalizedNumber(
        base::ASCIIToUTF16(base::StringPrintf("%0*d", digits, value)));
  }

  void AddField(std::u16string visible_value,
                std::vector<std::u16string> measured) {
    DateTimeEditElement::Part part;
    part.is_field = true;
    part.text = std::move(visible_value);
    part.measured = std::move(measured);
    parts_.push_back(std::move(part));
  }

  // Has the texts of DateTimeNumericFieldElement::MaximumWidth(). `maximum` is
  // the end of its range, which the value may be beyond.
  void AddNumericField(std::u16string placeholder,
                       int maximum,
                       const Range& hard_limits,
                       int value) {
    const std::u16string value_text =
        has_value_ ? FormatValue(hard_limits.ClampValue(value), hard_limits)
                   : std::u16string();
    AddField(has_value_ ? value_text : placeholder,
             {placeholder, FormatValue(maximum, hard_limits), value_text});
  }

  // Has the texts of DateTimeSymbolicFieldElement::MaximumWidth().
  void AddSymbolicField(const std::vector<std::u16string>& symbols, int value) {
    size_t length = 0;
    for (const std::u16string& symbol : symbols) {
      length = std::max(length, symbol.size());
    }
    const std::u16string empty_value(length, u'-');
    std::vector<std::u16string> measured = {empty_value};
    measured.insert(measured.end(), symbols.begin(), symbols.end());
    AddField(has_value_ ? symbols[value] : empty_value, std::move(measured));
  }

  const raw_ref<const DateTimeEditElement::LayoutParameters> parameters_;
  const raw_ref<const DateComponents> date_;
  const bool has_value_;
  Range day_range_{1, 31};
  Range hour23_range_{0, 23};
  Range minute_range_{0, 59};
  Range second_range_{0, 59};
  Range millisecond_range_{0, 999};
  std::vector<DateTimeEditElement::Part> parts_;
};

}  // namespace

DateTimeEditElement::LayoutParameters::LayoutParameters() = default;
DateTimeEditElement::LayoutParameters::~LayoutParameters() = default;

DateTimeEditElement::Part::Part() = default;
DateTimeEditElement::Part::Part(Part&&) = default;
DateTimeEditElement::Part& DateTimeEditElement::Part::operator=(Part&&) =
    default;
DateTimeEditElement::Part::~Part() = default;

// static
DateTimeEditElement* DateTimeEditElement::Create(Document& document) {
  auto* const element =
      bindings::MakeGarbageCollected<DateTimeEditElement>(document);
  element->SetShadowPseudoId(u"-webkit-datetime-edit");
  element->SetAttributeWithoutValidation(u"id", kIdDateTimeEdit);
  element->SetInlineStyleProperties(u"unicode-bidi: normal");

  HTMLDivElement* const fields_wrapper = HTMLDivElement::Create(document);
  fields_wrapper->SetShadowPseudoId(u"-webkit-datetime-edit-fields-wrapper");
  fields_wrapper->SetInlineStyleProperties(u"unicode-bidi: normal");
  fields_wrapper->ParserAppendChild(document.CreateTextNode(u""));
  element->ParserAppendChild(fields_wrapper);
  return element;
}

DateTimeEditElement::DateTimeEditElement(Document& document)
    : HTMLDivElement(document) {}

DateTimeEditElement::~DateTimeEditElement() = default;

void DateTimeEditElement::SetValue(const LayoutParameters& parameters,
                                   const DateComponents& date,
                                   bool has_value) {
  DateTimeEditBuilder builder(parameters, date, has_value);
  const bool is_format =
      date_time_format::Parse(parameters.date_time_format, builder);
  DCHECK(is_format);
  std::vector<Part> parts = builder.TakeParts();
  if (parts == parts_) {
    return;
  }
  parts_ = std::move(parts);

  std::u16string text;
  for (const Part& part : parts_) {
    text += part.text;
  }
  static_cast<Text*>(FirstChild()->FirstChild())->SetData(text);
  // AdjustStyle() goes by the value.
  style_invalidation::DidChangeStyleOf(*this);
}

void DateTimeEditElement::AdjustStyle(ComputedStyleBuilder& builder) const {
  // DateTimeFieldElement::MaximumWidth(): twice the padding of a field in
  // input_multiple_fields.css, which the page's zoom doesn't change.
  const Window* const window = GetDocument().DefaultView();
  const float padding = 2 * (window ? window->LayoutZoomFactor() : 1);

  float width = 0;
  for (const Part& part : parts_) {
    float part_width = 0;
    for (const std::u16string& text : part.measured) {
      part_width = std::max(
          part_width, ComputeTextWidth(text, builder.GetFont()->GetFont()));
    }
    width += part_width + (part.is_field ? padding : 0);
  }
  const Length length = Length::Fixed(std::ceil(width));
  if (IsHorizontalWritingMode(builder.GetWritingMode())) {
    builder.SetWidth(length);
  } else {
    builder.SetHeight(length);
  }
  builder.SetCustomStyleCallbackDependsOnFont();
}

}  // namespace mitto
