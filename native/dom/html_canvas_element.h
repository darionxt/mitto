// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2007 Alp Toker <alp@atoker.com>
// Copyright (C) 2010 Torch Mobile (Beijing) Co. Ltd. All rights reserved.
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The canvas element. Its contexts are the Runtime's later work, so what it
// has is its size, which its attributes give.
//
// Upstream: third_party/blink/renderer/core/html/canvas/html_canvas_element.h
// Upstream: third_party/blink/renderer/core/html/canvas/html_canvas_element.cc

#ifndef MITTO_DOM_HTML_CANVAS_ELEMENT_H_
#define MITTO_DOM_HTML_CANVAS_ELEMENT_H_

#include <stdint.h>

#include <string_view>

#include "mitto/dom/html_element.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {

class HTMLCanvasElement final : public HTMLElement {
 public:
  static HTMLCanvasElement* Create(Document& document);

  explicit HTMLCanvasElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface: the attribute's non-negative integer, or
  // else 300 by 150, as Blink's canvas size is. Setting them throws only for a
  // canvas whose control went to an OffscreenCanvas, which none does yet.
  uint32_t Width() const;
  void SetWidth(uint32_t value, bindings::ExceptionState& exception_state);
  uint32_t Height() const;
  void SetHeight(uint32_t value, bindings::ExceptionState& exception_state);
  gfx::Size Size() const;

 protected:
  // Element: a change of width or height changes the natural size of its box.
  // A change of content, where CanvasDrawElement is on, that makes the canvas
  // drawable or not reattaches what it holds, whose object and embed elements
  // may then load, or not.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 private:
  static uint32_t Dimension(const Element& element,
                            std::u16string_view name,
                            uint32_t default_value);
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_CANVAS_ELEMENT_H_
