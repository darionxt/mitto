// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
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
// The thumb of an <input type=range>. What dragging it does comes with input
// (roadmap, M9).
//
// Upstream: third_party/blink/renderer/core/html/forms/slider_thumb_element.h
// Upstream: third_party/blink/renderer/core/html/forms/slider_thumb_element.cc

#ifndef MITTO_DOM_SLIDER_THUMB_ELEMENT_H_
#define MITTO_DOM_SLIDER_THUMB_ELEMENT_H_

#include "mitto/dom/html_div_element.h"

namespace mitto {

class ComputedStyleBuilder;
class Document;

class SliderThumbElement final : public HTMLDivElement {
 public:
  static SliderThumbElement* Create(Document& document);

  explicit SliderThumbElement(Document& document);

  // Layout places the thumb by the value, so a new one asks for another layout
  // (block_layout_algorithm.cc).
  void SetPositionFromValue();

  // Element: the theme's look and size, unless a page gives the control another
  // look.
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_SLIDER_THUMB_ELEMENT_H_
