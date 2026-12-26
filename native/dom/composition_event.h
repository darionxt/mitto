// Copyright (C) 2009 Apple Inc. All rights reserved.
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
// The UI Events specification's CompositionEvent, which an input method fires
// while it composes text. A Page has none, so only a page's scripts make one.
//
// Upstream: third_party/blink/renderer/core/events/composition_event.h
// Upstream: third_party/blink/renderer/core/events/composition_event.cc

#ifndef MITTO_DOM_COMPOSITION_EVENT_H_
#define MITTO_DOM_COMPOSITION_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/ui_event.h"

namespace mitto {

class Window;

class CompositionEvent final : public UIEvent {
 public:
  static CompositionEvent* Create(const std::u16string& type,
                                  const bindings::CompositionEventInit& init);

  CompositionEvent(const std::u16string& type,
                   const bindings::CompositionEventInit& init);
  ~CompositionEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  const std::u16string& Data() const { return data_; }
  void InitCompositionEvent(const std::u16string& type,
                            bool bubbles,
                            bool cancelable,
                            Window* view,
                            const std::u16string& data);

  // Event:
  bool IsCompositionEvent() const override;

 private:
  std::u16string data_;
};

}  // namespace mitto

#endif  // MITTO_DOM_COMPOSITION_EVENT_H_
