// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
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
// The input type image, as Blink's ImageInputType: a button whose value is
// its value attribute, which dir=auto does not read, and which is not in a
// form's elements.
//
// Upstream: third_party/blink/renderer/core/html/forms/image_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/image_input_type.cc

#ifndef MITTO_DOM_IMAGE_INPUT_TYPE_H_
#define MITTO_DOM_IMAGE_INPUT_TYPE_H_

#include <optional>
#include <string>

#include "mitto/dom/base_button_input_type.h"

namespace mitto {

class ImageInputType final : public BaseButtonInputType {
 public:
  explicit ImageInputType(HTMLInputElement& element);

  // InputType:
  bool IsAutoDirectionalityFormAssociated() const override;
  // Never a candidate for constraint validation.
  bool SupportsValidation() const override;
  std::optional<std::u16string> ResultForDialogSubmit() const override;
  // As the submitter, the x and y of where its click was, as name.x and
  // name.y, or x and y without a name. Blink keeps where an activation's
  // click was, which a Page's input does not give it, so they are 0, as
  // they are in Blink for a button that no click activated.
  bool IsFormDataAppendable() const override;
  void AppendToFormData(FormData& form_data) const override;
  bool CanBeSuccessfulSubmitButton() const override;
  // Takes an activation of an input of a form that is not disabled as
  // handled, as Blink's does once it has prepared the submission, which
  // comes with submission (runtime.md).
  void HandleDOMActivateEvent(Event& event) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_IMAGE_INPUT_TYPE_H_
