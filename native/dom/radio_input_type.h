// Copyright (C) 2010 Google Inc. All rights reserved.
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
// The input type radio, as Blink's RadioInputType. HTMLInputElement keeps its
// checkedness, what a click does to it and, for a radio button, its group.
//
// Upstream: third_party/blink/renderer/core/html/forms/radio_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/radio_input_type.cc

#ifndef MITTO_DOM_RADIO_INPUT_TYPE_H_
#define MITTO_DOM_RADIO_INPUT_TYPE_H_

#include "mitto/dom/base_checkable_input_type.h"

namespace mitto {

class RadioInputType final : public BaseCheckableInputType {
 public:
  explicit RadioInputType(HTMLInputElement& element);

  // InputType: in a group of a name in which a radio button is required and
  // none is checked, the group of its form owner or of its tree
  // (HTMLInputElement::RadioButtonGroup()).
  bool ValueMissing(std::u16string_view value) const override;
  // An arrow key gives the focus to the next radio button of the group that
  // can have it, or to the one before, around the ends, and clicks it.
  void HandleKeydownEvent(KeyboardEvent& event) override;
  // Space's keyup clicks one that is not checked.
  void HandleKeyupEvent(KeyboardEvent& event) override;

 protected:
  std::u16string ValueMissingText() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_RADIO_INPUT_TYPE_H_
