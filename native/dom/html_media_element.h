// Copyright (C) 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All rights
// reserved.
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
// HTMLMediaElement, of the audio and video elements. Playing media stays out
// of the Runtime, so what it has beyond its reflected attributes is what
// needs no media.
//
// Upstream: third_party/blink/renderer/core/html/media/html_media_element.h
// Upstream: third_party/blink/renderer/core/html/media/html_media_element.cc

#ifndef MITTO_DOM_HTML_MEDIA_ELEMENT_H_
#define MITTO_DOM_HTML_MEDIA_ELEMENT_H_

#include <string>

#include "mitto/dom/html_element.h"

namespace mitto {

class HTMLMediaElement : public HTMLElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. preload, as Blink's PreloadType() reads
  // it: "none", "metadata", or "auto" for an empty value, and "metadata" for
  // a missing or another one, on a connection that is not cellular.
  std::u16string Preload() const;
  void SetPreload(const std::u16string& value);
  // Whether Chrome plays `type`, a MIME type with a codecs parameter:
  // "probably", "maybe" or an empty string.
  std::u16string CanPlayType(const std::u16string& type) const;

  // HTMLElement's: interactive content with a controls attribute.
  bool IsInteractiveContent() const override;
  // Element's: an element with controls can have the focus, whatever its
  // style, as a media element out of full screen goes by what it supports
  // alone, and is in the sequential navigation order by default.
  FocusableState SupportsFocus() const override;
  FocusableState IsFocusableState() const override;
  int32_t DefaultTabIndex() const override;

 protected:
  HTMLMediaElement(Document& document, const std::u16string& local_name);
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_MEDIA_ELEMENT_H_
