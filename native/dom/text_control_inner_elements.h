// Copyright (C) 2006, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// The elements in a text field or a textarea that hold its text, as the user
// agent's shadow tree of the control has them.
//
// Upstream: third_party/blink/renderer/core/html/forms/text_control_inner_elements.h
// Upstream: third_party/blink/renderer/core/html/forms/text_control_inner_elements.cc

#ifndef MITTO_DOM_TEXT_CONTROL_INNER_ELEMENTS_H_
#define MITTO_DOM_TEXT_CONTROL_INNER_ELEMENTS_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/html_div_element.h"

namespace mitto {

class ComputedStyle;
class Document;
class Event;
class StyleEngine;

// What is around the inner editor of a text field that has buttons beside it.
class EditingViewPortElement final : public HTMLDivElement {
 public:
  static EditingViewPortElement* Create(Document& document);

  explicit EditingViewPortElement(Document& document);

  // Element:
  scoped_refptr<const ComputedStyle> CustomStyleForLayoutObject(
      StyleEngine& engine) override;
  FocusableState SupportsFocus() const override;
};

class TextControlInnerEditorElement final : public HTMLDivElement {
 public:
  static TextControlInnerEditorElement* Create(Document& document);

  explicit TextControlInnerEditorElement(Document& document);

  // Node: a scroll event of the text is one of the control for a page, which
  // hears of nothing in here.
  void DefaultEventHandler(Event& event) override;
  // Element: what the host's style gives, whether the host can be edited and
  // whether it has the focus. A change of either of the last two renews every
  // style (style_invalidation.cc).
  scoped_refptr<const ComputedStyle> CustomStyleForLayoutObject(
      StyleEngine& engine) override;
  // The control has the focus for it.
  FocusableState SupportsFocus() const override;
  // Both are the control's. An editor that has none any more, as undoing an
  // edit can reach one, takes all and tells no one.
  std::u16string FilterBeforeTextInserted(const std::u16string& text) override;
  void NotifyEditableContentChanged() override;
};

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_CONTROL_INNER_ELEMENTS_H_
