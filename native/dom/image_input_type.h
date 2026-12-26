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
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// The input type image, as Blink's ImageInputType: a button whose value is
// its value attribute, which dir=auto does not read, and which is not in a
// form's elements, and whose image the element's ImageLoader loads, from src,
// as Blink's view loads it on a new src and on the attachment of a layout
// object that shows the image rather than the alt text.
//
// Upstream: third_party/blink/renderer/core/html/forms/image_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/image_input_type.cc

#ifndef MITTO_DOM_IMAGE_INPUT_TYPE_H_
#define MITTO_DOM_IMAGE_INPUT_TYPE_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/base_button_input_type.h"

namespace mitto {

class ImageInputType final : public BaseButtonInputType {
 public:
  explicit ImageInputType(HTMLInputElement& element);

  // InputType:
  bool IsAutoDirectionalityFormAssociated() const override;
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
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
  // Its label is that of a button without an image, which has no box, or the
  // alternative text as it was when the tree was made or its alt last changed.
  void AltAttributeChanged() override;
  void ValueAttributeChanged() override;
  // A new src loads, for one of a document with a context, which Blink asks
  // before it makes the loader.
  void SrcAttributeChanged() override;
  // OnAttachWithLayoutObject(): a layout object of the image loads it, and
  // one of the alt text does nothing.
  void OnAttach() override;
  // Which the layout object shows: the alt text once no image loads or one
  // fails, and the image once one loads, whose change Blink reattaches.
  void EnsureFallbackContent() override;
  void EnsurePrimaryContent() override;
  // With no layout box: the attribute, as a non-negative integer, else the
  // natural size of an image that it has.
  uint32_t Width() const override;
  uint32_t Height() const override;

  // Whether it shows its alternative text in place of an image.
  bool HasFallbackContent() const { return use_fallback_content_; }

 private:
  void CreateShadowSubtree(ShadowRoot& root) override;
  // Puts the parts of what it shows now in the place of the others, if it has
  // any yet.
  void RenewShadowSubtree();

  bool use_fallback_content_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_IMAGE_INPUT_TYPE_H_
