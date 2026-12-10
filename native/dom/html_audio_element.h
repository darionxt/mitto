// Copyright (C) 2007, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2007, 2010, 2011, 2012, 2013 Apple Inc. All rights reserved.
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
// The audio element, which new Audio() makes too. Playing media stays out of
// the Runtime, so its members beyond its attributes are Known Gaps.
//
// Upstream: third_party/blink/renderer/core/html/media/html_audio_element.h
// Upstream: third_party/blink/renderer/core/html/media/html_audio_element.cc

#ifndef MITTO_DOM_HTML_AUDIO_ELEMENT_H_
#define MITTO_DOM_HTML_AUDIO_ELEMENT_H_

#include <optional>
#include <string>

#include "mitto/dom/html_media_element.h"

namespace mitto {

class HTMLAudioElement final : public HTMLMediaElement {
 public:
  static HTMLAudioElement* Create(Document& document);
  // new Audio(src), in the current window's document: preload is "auto",
  // and src the URL given, as Blink's CreateForJSConstructor() sets them.
  static HTMLAudioElement* CreateForJSConstructor(
      const std::optional<std::u16string>& src);

  explicit HTMLAudioElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_AUDIO_ELEMENT_H_
