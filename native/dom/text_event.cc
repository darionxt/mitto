// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/text_event.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_text_event.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/document_fragment.h"

namespace mitto {

// static
TextEvent* TextEvent::Create() {
  return bindings::MakeGarbageCollected<TextEvent>();
}

// static
TextEvent* TextEvent::Create(Window& window,
                             const std::u16string& data,
                             bool is_line_break) {
  bindings::UIEventInit init;
  init.bubbles = true;
  init.cancelable = true;
  init.composed = true;
  init.view = &window;
  auto* const event =
      bindings::MakeGarbageCollected<TextEvent>(init, data, is_line_break);
  event->SetTrusted(true);
  return event;
}

// static
TextEvent* TextEvent::CreateForPlainTextPaste(Window& window,
                                              const std::u16string& data) {
  TextEvent* const event = Create(window, data, /*is_line_break=*/false);
  event->is_paste_ = true;
  return event;
}

// static
TextEvent* TextEvent::CreateForFragmentPaste(Window& window,
                                             DocumentFragment& fragment,
                                             DataTransfer* data_transfer) {
  TextEvent* const event = CreateForPlainTextPaste(window, std::u16string());
  event->pasting_fragment_ = &fragment;
  event->data_transfer_ = data_transfer;
  return event;
}

// static
TextEvent* TextEvent::CreateForDrop(Window& window,
                                    const std::u16string& data) {
  TextEvent* const event = Create(window, data, /*is_line_break=*/false);
  event->is_drop_ = true;
  return event;
}

TextEvent::TextEvent() : UIEvent(u"", bindings::UIEventInit()) {}

TextEvent::TextEvent(const bindings::UIEventInit& init,
                     const std::u16string& data,
                     bool is_line_break)
    : UIEvent(u"textInput", init), data_(data), is_line_break_(is_line_break) {}

TextEvent::~TextEvent() = default;

const bindings::WrapperTypeInfo* TextEvent::GetWrapperTypeInfo() const {
  return &bindings::V8TextEvent::kWrapperTypeInfo;
}

void TextEvent::Trace(cppgc::Visitor* visitor) const {
  UIEvent::Trace(visitor);
  visitor->Trace(pasting_fragment_);
  visitor->Trace(data_transfer_);
}

void TextEvent::InitTextEvent(const std::u16string& type,
                              bool bubbles,
                              bool cancelable,
                              Window* view,
                              const std::u16string& data) {
  if (IsBeingDispatched()) {
    return;
  }
  InitUIEvent(type, bubbles, cancelable, view, 0);
  data_ = data;
}

bool TextEvent::IsTextEvent() const {
  return true;
}

}  // namespace mitto
