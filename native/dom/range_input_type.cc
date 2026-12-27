// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/range_input_type.cc

#include "mitto/dom/range_input_type.h"

#include <algorithm>

#include "base/check.h"
#include "base/strings/string_util.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slider_thumb_element.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_text_types.h"
#include "mitto/style/writing_mode_utils.h"

namespace mitto {

namespace {

constexpr int kRangeDefaultMinimum = 0;
constexpr int kRangeDefaultMaximum = 100;
constexpr int kRangeDefaultStep = 1;
constexpr int kRangeDefaultStepBase = 0;
constexpr int kRangeStepScaleFactor = 1;

Decimal EnsureMaximum(const Decimal& proposed_value, const Decimal& minimum) {
  return proposed_value >= minimum ? proposed_value : minimum;
}

std::u16string_view AttributeOf(const HTMLInputElement& element,
                                std::u16string_view name) {
  const std::u16string* const value = element.FindAttribute(name);
  return value ? std::u16string_view(*value) : std::u16string_view();
}

}  // namespace

RangeInputType::RangeInputType(HTMLInputElement& element)
    : InputType(Type::kRange, element) {}

InputType::ValueMode RangeInputType::GetValueMode() const {
  return ValueMode::kValue;
}

StepRange RangeInputType::CreateStepRange(
    AnyStepHandling any_step_handling) const {
  static const StepRange::StepDescription step_description(
      kRangeDefaultStep, kRangeDefaultStepBase, kRangeStepScaleFactor);

  // FindStepBase().
  Decimal step_base =
      ParseToNumber(AttributeOf(GetElement(), u"min"), Decimal::Nan());
  if (!step_base.IsFinite()) {
    step_base = ParseToNumber(AttributeOf(GetElement(), u"value"),
                              kRangeDefaultStepBase);
  }
  const Decimal minimum =
      ParseToNumber(AttributeOf(GetElement(), u"min"), kRangeDefaultMinimum);
  const Decimal maximum = EnsureMaximum(
      ParseToNumber(AttributeOf(GetElement(), u"max"), kRangeDefaultMaximum),
      minimum);

  const Decimal step = StepRange::ParseStep(any_step_handling, step_description,
                                            AttributeOf(GetElement(), u"step"));
  // Range type always has range limitations because it has default
  // minimum/maximum.
  // https://html.spec.whatwg.org/C/#range-state-(type=range):concept-input-min-default
  const bool has_min = true;
  const bool has_max = true;
  return StepRange(step_base, minimum, maximum, has_min, has_max,
                   /*has_reversed_range=*/false, step, step_description);
}

Decimal RangeInputType::ParseToNumber(std::u16string_view value,
                                      const Decimal& default_value) const {
  return ParseToDecimalForNumberType(value, default_value);
}

std::u16string RangeInputType::Serialize(const Decimal& value) const {
  if (!value.IsFinite()) {
    return std::u16string();
  }
  return SerializeForNumberType(value);
}

void RangeInputType::SanitizeValueInResponseToMinOrMaxAttributeChange() {
  if (GetElement().HasDirtyValue()) {
    GetElement().SetValue(GetElement().Value());
  } else {
    GetElement().SetNonDirtyValue(GetElement().Value());
  }
  GetElement().UpdateView();
}

void RangeInputType::StepAttributeChanged() {
  if (GetElement().HasDirtyValue()) {
    GetElement().SetValue(GetElement().Value());
  } else {
    GetElement().SetNonDirtyValue(GetElement().Value());
  }
  GetElement().UpdateView();
}

void RangeInputType::CreateShadowSubtree(ShadowRoot& root) {
  Document& document = GetElement().GetDocument();
  HTMLDivElement* const track = HTMLDivElement::Create(document);
  track->SetShadowPseudoId(kPseudoSliderTrack);
  track->SetAttributeWithoutValidation(u"id", kIdSliderTrack);
  SliderThumbElement* const thumb = SliderThumbElement::Create(document);
  thumb->SetAttributeWithoutValidation(u"id", kIdSliderThumb);
  track->ParserAppendChild(thumb);
  HTMLDivElement* const container = HTMLDivElement::Create(document);
  container->SetShadowPseudoId(kPseudoSliderContainer);
  container->ParserAppendChild(track);
  root.ParserAppendChild(container);
}

void RangeInputType::UpdateView() {
  static_cast<SliderThumbElement*>(
      GetElement().UserAgentShadowRoot()->GetElementById(kIdSliderThumb))
      ->SetPositionFromValue();
}

void RangeInputType::AdjustStyle(ComputedStyleBuilder& builder) const {
  builder.SetInlineBlockBaselineEdge(EInlineBlockBaselineEdge::kBorderBox);
}

std::u16string RangeInputType::SanitizeValue(
    std::u16string_view proposed) const {
  StepRange step_range(CreateStepRange(kRejectAny));
  const Decimal proposed_numeric_value =
      ParseToNumber(proposed, step_range.DefaultValue());
  return SerializeForNumberType(step_range.ClampValue(proposed_numeric_value));
}

// Its sanitization never empties a value, so it never warns, as in Chrome.
void RangeInputType::WarnIfValueIsInvalid(std::u16string_view value) const {
  if (value.empty() || !GetElement().SanitizeValue(value).empty()) {
    return;
  }
  AddWarningToConsole(
      "The specified value {} cannot be parsed, or is out of range.", value);
}

void RangeInputType::HandleKeydownEvent(KeyboardEvent& event) {
  if (GetElement().IsDisabledFormControl()) {
    return;
  }

  const std::u16string& key = event.Key();

  const Decimal current = ParseToNumberOrNaN(GetElement().Value());
  DCHECK(current.IsFinite());

  const StepRange step_range(CreateStepRange(kRejectAny));

  // FIXME: We can't use stepUp() for the step value "any". So, we increase
  // or decrease the value by 1/100 of the value range. Is it reasonable?
  const Decimal step = base::EqualsCaseInsensitiveASCII(
                           AttributeOf(GetElement(), u"step"), u"any")
                           ? (step_range.Maximum() - step_range.Minimum()) / 100
                           : step_range.Step();
  const Decimal big_step =
      std::max((step_range.Maximum() - step_range.Minimum()) / 10, step);

  // Blink takes `appearance: slider-vertical` for `writing-mode: vertical-rl;
  // direction: rtl` only with a feature that is off in Chrome.
  const ComputedStyle* const style = GetElement().GetComputedStyle();
  const PhysicalToLogical<std::u16string_view> key_mapper(
      style ? style->GetWritingDirection()
            : WritingDirectionMode(WritingMode::kHorizontalTb,
                                   TextDirection::kLtr),
      u"ArrowUp", u"ArrowRight", u"ArrowDown", u"ArrowLeft");
  const bool is_up =
      key == key_mapper.InlineEnd() || key == key_mapper.LineOver();
  const bool is_down =
      key == key_mapper.InlineStart() || key == key_mapper.LineUnder();

  Decimal new_value;
  if (is_up) {
    new_value = current + step;
  } else if (is_down) {
    new_value = current - step;
  } else if (key == u"PageUp") {
    new_value = current + big_step;
  } else if (key == u"PageDown") {
    new_value = current - big_step;
  } else if (key == u"Home") {
    new_value = step_range.Minimum();
  } else if (key == u"End") {
    new_value = step_range.Maximum();
  } else {
    return;  // Did not match any key binding.
  }

  new_value = step_range.ClampValue(new_value);

  if (new_value != current) {
    const EventQueueScope scope;
    SetValueAsDecimal(new_value,
                      TextFieldEventBehavior::kDispatchInputAndChangeEvent);
  }

  event.SetDefaultHandled();
}

double RangeInputType::ValueAsDouble() const {
  return ParseToDoubleForNumberType(GetElement().Value());
}

void RangeInputType::SetValueAsDouble(
    double new_value,
    bindings::ExceptionState& exception_state) const {
  SetValueAsDecimal(Decimal::FromDouble(new_value),
                    TextFieldEventBehavior::kDispatchNoEvent);
}

bool RangeInputType::SupportsRequired() const {
  return false;
}

std::u16string RangeInputType::ValueNotEqualText(const Decimal& value) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kValueNotEqual,
                                             LocalizeValue(Serialize(value)));
}

std::u16string RangeInputType::RangeOverflowText(const Decimal& maximum) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kRangeOverflow,
                                             LocalizeValue(Serialize(maximum)));
}

std::u16string RangeInputType::RangeUnderflowText(
    const Decimal& minimum) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kRangeUnderflow,
                                             LocalizeValue(Serialize(minimum)));
}

std::u16string RangeInputType::RangeInvalidText(const Decimal& minimum,
                                                const Decimal& maximum) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kRangeReversed,
                                             LocalizeValue(Serialize(minimum)),
                                             LocalizeValue(Serialize(maximum)));
}

}  // namespace mitto
