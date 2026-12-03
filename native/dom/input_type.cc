// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2009, 2010, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/html/forms/input_type.cc

#include "mitto/dom/input_type.h"

#include <array>
#include <utility>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/base_button_input_type.h"
#include "mitto/dom/base_checkable_input_type.h"
#include "mitto/dom/base_temporal_input_type.h"
#include "mitto/dom/button_input_type.h"
#include "mitto/dom/checkbox_input_type.h"
#include "mitto/dom/color_input_type.h"
#include "mitto/dom/email_input_type.h"
#include "mitto/dom/file_input_type.h"
#include "mitto/dom/hidden_input_type.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/image_input_type.h"
#include "mitto/dom/number_input_type.h"
#include "mitto/dom/password_input_type.h"
#include "mitto/dom/radio_input_type.h"
#include "mitto/dom/range_input_type.h"
#include "mitto/dom/reset_input_type.h"
#include "mitto/dom/search_input_type.h"
#include "mitto/dom/submit_input_type.h"
#include "mitto/dom/telephone_input_type.h"
#include "mitto/dom/text_input_type.h"
#include "mitto/dom/url_input_type.h"

namespace mitto {

namespace {

// input_type_names.json5's names, but "datetime", which names no type, in
// the order of InputType::Type.
constexpr std::array<std::pair<std::u16string_view, InputType::Type>, 22>
    kTypeNames = {{
        {u"button", InputType::Type::kButton},
        {u"checkbox", InputType::Type::kCheckbox},
        {u"color", InputType::Type::kColor},
        {u"date", InputType::Type::kDate},
        {u"datetime-local", InputType::Type::kDateTimeLocal},
        {u"email", InputType::Type::kEmail},
        {u"file", InputType::Type::kFile},
        {u"hidden", InputType::Type::kHidden},
        {u"image", InputType::Type::kImage},
        {u"month", InputType::Type::kMonth},
        {u"number", InputType::Type::kNumber},
        {u"password", InputType::Type::kPassword},
        {u"radio", InputType::Type::kRadio},
        {u"range", InputType::Type::kRange},
        {u"reset", InputType::Type::kReset},
        {u"search", InputType::Type::kSearch},
        {u"submit", InputType::Type::kSubmit},
        {u"tel", InputType::Type::kTelephone},
        {u"text", InputType::Type::kText},
        {u"time", InputType::Type::kTime},
        {u"url", InputType::Type::kURL},
        {u"week", InputType::Type::kWeek},
    }};

}  // namespace

// static
InputType* InputType::Create(HTMLInputElement& element,
                             std::u16string_view type_name) {
  // Blink's INPUT_TYPES list, by the normalized name.
  Type type = Type::kText;
  for (const auto& [name, named_type] : kTypeNames) {
    if (name == type_name) {
      type = named_type;
      break;
    }
  }
  switch (type) {
    case Type::kButton:
      return bindings::MakeGarbageCollected<ButtonInputType>(element);
    case Type::kCheckbox:
      return bindings::MakeGarbageCollected<CheckboxInputType>(element);
    case Type::kColor:
      return bindings::MakeGarbageCollected<ColorInputType>(element);
    case Type::kDate:
    case Type::kDateTimeLocal:
    case Type::kMonth:
    case Type::kTime:
    case Type::kWeek:
      return bindings::MakeGarbageCollected<BaseTemporalInputType>(type,
                                                                   element);
    case Type::kEmail:
      return bindings::MakeGarbageCollected<EmailInputType>(element);
    case Type::kFile:
      return bindings::MakeGarbageCollected<FileInputType>(element);
    case Type::kHidden:
      return bindings::MakeGarbageCollected<HiddenInputType>(element);
    case Type::kImage:
      return bindings::MakeGarbageCollected<ImageInputType>(element);
    case Type::kNumber:
      return bindings::MakeGarbageCollected<NumberInputType>(element);
    case Type::kPassword:
      return bindings::MakeGarbageCollected<PasswordInputType>(element);
    case Type::kRadio:
      return bindings::MakeGarbageCollected<RadioInputType>(element);
    case Type::kRange:
      return bindings::MakeGarbageCollected<RangeInputType>(element);
    case Type::kReset:
      return bindings::MakeGarbageCollected<ResetInputType>(element);
    case Type::kSearch:
      return bindings::MakeGarbageCollected<SearchInputType>(element);
    case Type::kSubmit:
      return bindings::MakeGarbageCollected<SubmitInputType>(element);
    case Type::kTelephone:
      return bindings::MakeGarbageCollected<TelephoneInputType>(element);
    case Type::kText:
      return bindings::MakeGarbageCollected<TextInputType>(element);
    case Type::kURL:
      return bindings::MakeGarbageCollected<URLInputType>(element);
  }
  NOTREACHED();
}

// static
std::u16string_view InputType::NormalizeTypeName(const std::u16string* value) {
  if (!value || value->empty()) {
    return u"text";
  }
  const std::u16string lower = base::ToLowerASCII(*value);
  for (const auto& [name, type] : kTypeNames) {
    if (name == lower) {
      return name;
    }
  }
  return u"text";
}

InputType::InputType(Type type, HTMLInputElement& element)
    : type_(type), element_(&element) {}

InputType::~InputType() = default;

void InputType::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
}

std::u16string_view InputType::FormControlTypeAsString() const {
  return kTypeNames[static_cast<size_t>(type_)].first;
}

bool InputType::IsAutoDirectionalityFormAssociated() const {
  return false;
}

std::u16string InputType::SanitizeValue(std::u16string_view proposed) const {
  return std::u16string(proposed);
}

std::u16string InputType::ValueInFilenameValueMode() const {
  NOTREACHED();
}

bool InputType::CanSetValue(std::u16string_view) {
  return true;
}

void InputType::SetValue(const std::u16string& sanitized_value, bool) {
  // This SetValue() implementation is used only for ValueMode::kValue except
  // TextFieldInputType. That is to say, type=color, type=range, and temporal
  // input types.
  DCHECK_EQ(GetValueMode(), ValueMode::kValue);
  GetElement().SetNonAttributeValue(sanitized_value);
}

bool InputType::SupportsPlaceholder() const {
  return false;
}

bool InputType::SupportsReadOnly() const {
  return false;
}

bool InputType::ShouldRespectListAttribute() const {
  // InputType's and its overrides: TextFieldInputType's but
  // PasswordInputType's, BaseTemporalInputType's, RangeInputType's and
  // ColorInputType's.
  if (IsPasswordInputType()) {
    return false;
  }
  return IsTextFieldInputType() || IsBaseTemporalInputType() ||
         IsRangeInputType() || IsColorInputType();
}

bool InputType::IsCheckable() const {
  return false;
}

bool InputType::IsSteppable() const {
  switch (type_) {
    case Type::kDate:
    case Type::kDateTimeLocal:
    case Type::kMonth:
    case Type::kTime:
    case Type::kWeek:
    case Type::kNumber:
    case Type::kRange:
      return true;
    case Type::kButton:
    case Type::kCheckbox:
    case Type::kColor:
    case Type::kEmail:
    case Type::kFile:
    case Type::kHidden:
    case Type::kImage:
    case Type::kPassword:
    case Type::kRadio:
    case Type::kReset:
    case Type::kSearch:
    case Type::kSubmit:
    case Type::kTelephone:
    case Type::kText:
    case Type::kURL:
      return false;
  }
  NOTREACHED();
}

void InputType::SanitizeValueInResponseToMinOrMaxAttributeChange() {}

void InputType::StepAttributeChanged() {}

void InputType::MultipleAttributeChanged() {}

FileList* InputType::Files() {
  return nullptr;
}

bool InputType::SetFiles(FileList*) {
  return false;
}

void InputType::CopyNonAttributeProperties(const HTMLInputElement&) {}

StepRange InputType::CreateStepRange(AnyStepHandling) const {
  NOTREACHED();
}

Decimal InputType::ParseToNumber(std::u16string_view, const Decimal&) const {
  NOTREACHED();
}

std::u16string InputType::Serialize(const Decimal&) const {
  NOTREACHED();
}

StepRange InputType::CreateStepRange(
    AnyStepHandling any_step_handling,
    const Decimal& step_base_default,
    const Decimal& minimum_default,
    const Decimal& maximum_default,
    const StepRange::StepDescription& step_description,
    bool supports_reversed_range) const {
  const auto attribute = [this](std::u16string_view name) {
    const std::u16string* const value = GetElement().FindAttribute(name);
    return value ? std::u16string_view(*value) : std::u16string_view();
  };
  bool has_min = false;
  bool has_max = false;
  // FindStepBase().
  Decimal step_base = ParseToNumber(attribute(u"min"), Decimal::Nan());
  if (!step_base.IsFinite()) {
    step_base = ParseToNumber(attribute(u"value"), step_base_default);
  }
  Decimal minimum = ParseToNumber(attribute(u"min"), Decimal::Nan());
  if (minimum.IsFinite()) {
    has_min = true;
  } else {
    minimum = minimum_default;
  }
  Decimal maximum = ParseToNumber(attribute(u"max"), Decimal::Nan());
  if (maximum.IsFinite()) {
    has_max = true;
  } else {
    maximum = maximum_default;
  }
  const Decimal step = StepRange::ParseStep(any_step_handling, step_description,
                                            attribute(u"step"));
  const bool has_reversed_range =
      (has_min || has_max) && supports_reversed_range && maximum < minimum;
  return StepRange(step_base, minimum, maximum, has_min, has_max,
                   has_reversed_range, step, step_description);
}

}  // namespace mitto
