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
// The HTML Standard's ValidityState, what a listed element's validity
// attribute gives, the same object each time: the flags of the element's
// validity, as Blink's ListedElement and its subclasses find them each time
// one is read.
//
// Upstream: third_party/blink/renderer/core/html/forms/validity_state.h
// Upstream: third_party/blink/renderer/core/html/forms/validity_state.cc

#ifndef MITTO_DOM_VALIDITY_STATE_H_
#define MITTO_DOM_VALIDITY_STATE_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ListedElement;

class ValidityState final : public bindings::ScriptWrappable {
 public:
  explicit ValidityState(ListedElement* control);
  ValidityState(const ValidityState&) = delete;
  ValidityState& operator=(const ValidityState&) = delete;
  ~ValidityState() override;

  void Trace(cppgc::Visitor* visitor) const override;
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  std::u16string ValidationMessage() const;

  // The members of the interface.
  bool ValueMissing() const;
  bool TypeMismatch() const;
  bool PatternMismatch() const;
  bool TooLong() const;
  bool TooShort() const;
  bool RangeUnderflow() const;
  bool RangeOverflow() const;
  bool StepMismatch() const;
  bool BadInput() const;
  bool CustomError() const;
  bool Valid() const;

 private:
  cppgc::Member<ListedElement> control_;
};

}  // namespace mitto

#endif  // MITTO_DOM_VALIDITY_STATE_H_
