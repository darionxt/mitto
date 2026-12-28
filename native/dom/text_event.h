// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2007 Apple Inc. All rights reserved.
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
// The UI Events specification's legacy TextEvent, which Chrome fires as
// `textInput` before it inserts text. Scripts make one only with
// createEvent(), and set it up with initTextEvent().
//
// Upstream: third_party/blink/renderer/core/events/text_event.h
// Upstream: third_party/blink/renderer/core/events/text_event.cc

#ifndef MITTO_DOM_TEXT_EVENT_H_
#define MITTO_DOM_TEXT_EVENT_H_

#include <string>

#include "mitto/dom/ui_event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataTransfer;
class DocumentFragment;
class Window;

class TextEvent final : public UIEvent {
 public:
  // One of createEvent(), with an empty type and no data.
  static TextEvent* Create();
  // The textInput event, which is trusted, of `data` that the user types in
  // `window`. A line feed is a line break if `is_line_break`, else a paragraph.
  static TextEvent* Create(Window& window,
                           const std::u16string& data,
                           bool is_line_break);

  // The one before a paste of the plain text `data`, and that before one of
  // `fragment` into an editing host, whose input event has `data_transfer`.
  static TextEvent* CreateForPlainTextPaste(Window& window,
                                            const std::u16string& data);
  static TextEvent* CreateForFragmentPaste(Window& window,
                                           DocumentFragment& fragment,
                                           DataTransfer* data_transfer);
  // The one before a drop of the plain text `data`, which is empty for an
  // editing host.
  static TextEvent* CreateForDrop(Window& window, const std::u16string& data);

  TextEvent();
  TextEvent(const bindings::UIEventInit& init,
            const std::u16string& data,
            bool is_line_break);
  ~TextEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& Data() const { return data_; }
  void InitTextEvent(const std::u16string& type,
                     bool bubbles,
                     bool cancelable,
                     Window* view,
                     const std::u16string& data);

  bool IsLineBreak() const { return is_line_break_; }
  bool IsPaste() const { return is_paste_; }
  bool IsDrop() const { return is_drop_; }
  // Both are null but for a fragment's paste.
  DocumentFragment* PastingFragment() const { return pasting_fragment_.Get(); }
  mitto::DataTransfer* GetDataTransfer() const { return data_transfer_.Get(); }

  // Event:
  bool IsTextEvent() const override;

 private:
  std::u16string data_;
  bool is_line_break_ = false;
  bool is_paste_ = false;
  bool is_drop_ = false;
  cppgc::Member<DocumentFragment> pasting_fragment_;
  cppgc::Member<mitto::DataTransfer> data_transfer_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_EVENT_H_
