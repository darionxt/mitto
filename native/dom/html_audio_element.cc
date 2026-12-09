// Copyright (C) 2007, 2010, 2011, 2012, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2010 Apple Inc. All rights reserved.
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

#include "mitto/dom/html_audio_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_audio_element.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
HTMLAudioElement* HTMLAudioElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLAudioElement>(document);
}

// static
HTMLAudioElement* HTMLAudioElement::CreateForJSConstructor(
    const std::optional<std::u16string>& src) {
  HTMLAudioElement* const audio = Create(Window::Current().GetDocument());
  audio->SetAttributeWithoutValidation(u"preload", u"auto");
  if (src) {
    audio->SetAttributeWithoutValidation(u"src", *src);
  }
  return audio;
}

HTMLAudioElement::HTMLAudioElement(Document& document)
    : HTMLMediaElement(document, u"audio") {}

const bindings::WrapperTypeInfo* HTMLAudioElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLAudioElement::kWrapperTypeInfo;
}

}  // namespace mitto
