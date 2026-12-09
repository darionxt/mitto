// This file is part of the WebKit project.
//
// Copyright (C) 2009 Michelangelo De Simone <micdesim@gmail.com>
// Copyright (C) 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/validity_state.cc

#include "mitto/dom/validity_state.h"

#include "mitto/bindings/v8_validity_state.h"
#include "mitto/dom/listed_element.h"

namespace mitto {

ValidityState::ValidityState(ListedElement* control) : control_(control) {}

ValidityState::~ValidityState() = default;

void ValidityState::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(control_);
  bindings::ScriptWrappable::Trace(visitor);
}

const bindings::WrapperTypeInfo* ValidityState::GetWrapperTypeInfo() const {
  return &bindings::V8ValidityState::kWrapperTypeInfo;
}

std::u16string ValidityState::ValidationMessage() const {
  return control_->ValidationMessage();
}

bool ValidityState::ValueMissing() const {
  return control_->ValueMissing();
}

bool ValidityState::TypeMismatch() const {
  return control_->TypeMismatch();
}

bool ValidityState::PatternMismatch() const {
  return control_->PatternMismatch();
}

bool ValidityState::TooLong() const {
  return control_->TooLong();
}

bool ValidityState::TooShort() const {
  return control_->TooShort();
}

bool ValidityState::RangeUnderflow() const {
  return control_->RangeUnderflow();
}

bool ValidityState::RangeOverflow() const {
  return control_->RangeOverflow();
}

bool ValidityState::StepMismatch() const {
  return control_->StepMismatch();
}

bool ValidityState::BadInput() const {
  return control_->HasBadInput();
}

bool ValidityState::CustomError() const {
  return control_->CustomError();
}

bool ValidityState::Valid() const {
  return control_->Valid();
}

}  // namespace mitto
