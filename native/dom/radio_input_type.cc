// Copyright (C) 2005, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/radio_input_type.cc

#include "mitto/dom/radio_input_type.h"

#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/platform_locale.h"

namespace mitto {

RadioInputType::RadioInputType(HTMLInputElement& element)
    : BaseCheckableInputType(Type::kRadio, element) {}

bool RadioInputType::ValueMissing(std::u16string_view) const {
  HTMLInputElement& input = GetElement();
  const std::u16string* const name = input.FindAttribute(u"name");
  if (!name || name->empty()) {
    return false;
  }
  // RadioButtonGroupScope::IsInRequiredGroup() and
  // CheckedRadioButtonForGroup() of the form whose group it joined, or of its
  // tree, or for a radio button of no form that is not connected, the walk of
  // its tree from its root.
  if (const HTMLFormElement* const form = input.RadioButtonGroupForm()) {
    const HTMLFormElement::RadioGroupState state =
        form->GetRadioGroupState(*name);
    return state.has_required && !state.has_checked;
  }
  bool is_member = false;
  bool is_required = false;
  bool is_checked = false;
  for (const HTMLInputElement* const another : input.RadioButtonGroup()) {
    if (another == &input) {
      is_member = true;
    }
    if (another->Checked()) {
      is_checked = true;
    }
    if (another->FindAttribute(u"required")) {
      is_required = true;
    }
  }
  return is_member && is_required && !is_checked;
}

std::u16string RadioInputType::ValueMissingText() const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kValueMissingRadio);
}

}  // namespace mitto
